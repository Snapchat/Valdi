#import <XCTest/XCTest.h>
#import "valdi_core/SCValdiObjCConversionUtils.h"
#import "valdi_core/SCValdiObjCValueDelegate.h"
#include "valdi_core/cpp/Utils/DefaultValueMarshallers.hpp"
#include "valdi_core/cpp/Utils/ExceptionTracker.hpp"
#include "valdi_core/cpp/Utils/ValueMap.hpp"

@interface SCValdiTestSwiftDictionaryFactory : NSObject
+ (NSDictionary *)dictionaryWithKeyCount:(NSInteger)keyCount;
@end

namespace {

class NullTypesResolver : public ValdiIOS::ObjCTypesResolver {
public:
    Valdi::Ref<Valdi::PlatformObjectClassDelegate<ValdiIOS::ObjCValue>> getObjectClassDelegateForName(
        const Valdi::StringBox& /*className*/) const final {
        return nullptr;
    }

    Valdi::Ref<Valdi::PlatformEnumClassDelegate<ValdiIOS::ObjCValue>> getEnumClassDelegateForName(
        const Valdi::StringBox& /*enumName*/) const final {
        return nullptr;
    }

    Valdi::Ref<ValdiIOS::ObjCBlockHelper> getBlockHelperForSchema(
        const Valdi::ValueFunctionSchema& /*functionSchema*/) const final {
        return nullptr;
    }
};

class RecordingVisitor : public Valdi::PlatformMapValueVisitor<ValdiIOS::ObjCValue> {
public:
    explicit RecordingVisitor(NSUInteger stopAfter = NSUIntegerMax) : _stopAfter(stopAfter) {}

    bool visit(const ValdiIOS::ObjCValue& key,
               const ValdiIOS::ObjCValue& value,
               Valdi::ExceptionTracker& /*exceptionTracker*/) final {
        return record(key.getObject(), value.getObject());
    }

    bool visit(const Valdi::StringBox& key,
               const ValdiIOS::ObjCValue& value,
               Valdi::ExceptionTracker& /*exceptionTracker*/) final {
        return record(ValdiIOS::NSStringFromString(key), value.getObject());
    }

    NSArray *keys() const {
        return _keys;
    }

    NSArray *values() const {
        return _values;
    }

private:
    NSMutableArray *_keys = [NSMutableArray array];
    NSMutableArray *_values = [NSMutableArray array];
    NSUInteger _stopAfter;

    bool record(id key, id value) {
        [_keys addObject:key];
        [_values addObject:value];
        return _keys.count < _stopAfter;
    }
};

NSDictionary *makeObjCDictionary(NSInteger keyCount) {
    NSMutableDictionary *dictionary = [NSMutableDictionary dictionaryWithCapacity:keyCount];
    for (NSInteger i = 0; i < keyCount; i++) {
        dictionary[[NSString stringWithFormat:@"feature_%ld", (long)i]] = @(i * 2);
    }
    return [dictionary copy];
}

} // namespace

@interface SCValdiObjCMapMarshallingTests : XCTestCase
@end

@implementation SCValdiObjCMapMarshallingTests {
    NullTypesResolver _typesResolver;
    Valdi::Ref<ValdiIOS::ObjCValueDelegate> _delegate;
}

- (void)setUp
{
    [super setUp];
    _delegate = Valdi::makeShared<ValdiIOS::ObjCValueDelegate>(_typesResolver);
}

- (void)tearDown
{
    _delegate = nullptr;
    [super tearDown];
}

- (void)visit:(NSDictionary *)dictionary into:(RecordingVisitor &)visitor
{
    Valdi::SimpleExceptionTracker exceptionTracker;
    _delegate->visitMapKeyValues(ValdiIOS::ObjCValue::makeObject(dictionary), visitor, exceptionTracker);
    XCTAssertTrue((bool)exceptionTracker);
}

- (void)assertVisitMatchesEnumeration:(NSDictionary *)dictionary
{
    NSMutableArray *expectedKeys = [NSMutableArray array];
    NSMutableArray *expectedValues = [NSMutableArray array];
    for (id key in dictionary.keyEnumerator) {
        [expectedKeys addObject:key];
        [expectedValues addObject:dictionary[key]];
    }

    RecordingVisitor visitor;
    [self visit:dictionary into:visitor];

    XCTAssertEqualObjects(visitor.keys(), expectedKeys);
    XCTAssertEqualObjects(visitor.values(), expectedValues);
}

- (Valdi::Value)marshallStringKeyedMap:(NSDictionary *)dictionary exceptionTracker:(Valdi::ExceptionTracker &)exceptionTracker
{
    auto marshaller = Valdi::makeShared<Valdi::MapValueMarshaller<ValdiIOS::ObjCValue>>(
        _delegate,
        Valdi::makeShared<Valdi::StringValueMarshaller<ValdiIOS::ObjCValue>>(_delegate),
        Valdi::makeShared<Valdi::UntypedValueMarshaller<ValdiIOS::ObjCValue>>(_delegate));
    return marshaller->marshall(nullptr, ValdiIOS::ObjCValue::makeObject(dictionary), Valdi::ReferenceInfoBuilder(), exceptionTracker);
}

- (void)assertMarshalledMap:(const Valdi::Value &)value matches:(NSDictionary *)dictionary
{
    XCTAssertTrue(value.isMap());
    const auto *map = value.getMap();
    XCTAssertEqual(map->size(), (size_t)dictionary.count);
    for (NSString *key in dictionary) {
        auto entry = value.getMapValue(ValdiIOS::StringFromNSString(key));
        XCTAssertTrue(entry.isNumber(), @"missing %@", key);
        XCTAssertEqual(entry.toDouble(), [dictionary[key] doubleValue]);
    }
}

- (void)testPlainDictionaryVisitsEveryEntryInEnumerationOrder
{
    [self assertVisitMatchesEnumeration:makeObjCDictionary(20)];
}

- (void)testSwiftBridgedDictionaryVisitsEveryEntryInEnumerationOrder
{
    [self assertVisitMatchesEnumeration:[SCValdiTestSwiftDictionaryFactory dictionaryWithKeyCount:20]];
}

- (void)testDictionariesLargerThanTheStackBufferVisitEveryEntry
{
    [self assertVisitMatchesEnumeration:makeObjCDictionary(33)];
    [self assertVisitMatchesEnumeration:makeObjCDictionary(200)];
    [self assertVisitMatchesEnumeration:[SCValdiTestSwiftDictionaryFactory dictionaryWithKeyCount:200]];
}

- (void)testEmptyDictionaryVisitsNothing
{
    RecordingVisitor visitor;
    [self visit:@{} into:visitor];
    XCTAssertEqual(visitor.keys().count, (NSUInteger)0);
}

- (void)testVisitStopsWhenTheVisitorReturnsFalse
{
    RecordingVisitor small(3);
    [self visit:makeObjCDictionary(20) into:small];
    XCTAssertEqual(small.keys().count, (NSUInteger)3);

    RecordingVisitor large(40);
    [self visit:makeObjCDictionary(100) into:large];
    XCTAssertEqual(large.keys().count, (NSUInteger)40);
}

- (void)testNonStringKeysArePassedThroughUnchanged
{
    NSDictionary *dictionary = @{@1 : @"one", @"two" : @2, [NSNull null] : @3};
    [self assertVisitMatchesEnumeration:dictionary];
}

- (void)testMarshallsPlainAndSwiftBridgedDictionaries
{
    for (NSDictionary *dictionary in @[
             makeObjCDictionary(20),
             makeObjCDictionary(64),
             [SCValdiTestSwiftDictionaryFactory dictionaryWithKeyCount:20],
             [SCValdiTestSwiftDictionaryFactory dictionaryWithKeyCount:64],
         ]) {
        Valdi::SimpleExceptionTracker exceptionTracker;
        auto value = [self marshallStringKeyedMap:dictionary exceptionTracker:exceptionTracker];
        XCTAssertTrue((bool)exceptionTracker);
        [self assertMarshalledMap:value matches:dictionary];
    }
}

- (void)testUntypedConversionOfPlainAndSwiftBridgedDictionaries
{
    for (NSDictionary *dictionary in @[
             @{},
             makeObjCDictionary(20),
             makeObjCDictionary(64),
             [SCValdiTestSwiftDictionaryFactory dictionaryWithKeyCount:20],
             [SCValdiTestSwiftDictionaryFactory dictionaryWithKeyCount:64],
         ]) {
        [self assertMarshalledMap:ValdiIOS::ValueFromNSObject(dictionary) matches:dictionary];
    }
}

- (void)testUntypedConversionOfNestedDictionaries
{
    NSDictionary *inner = [SCValdiTestSwiftDictionaryFactory dictionaryWithKeyCount:40];
    auto value = ValdiIOS::ValueFromNSObject(@{@"inner" : inner, @"count" : @1});

    XCTAssertTrue(value.isMap());
    XCTAssertEqual(value.getMap()->size(), (size_t)2);
    XCTAssertEqual(value.getMapValue("count").toDouble(), 1.0);
    [self assertMarshalledMap:value.getMapValue("inner") matches:inner];
}

- (void)testNonStringKeyFailsStringKeyedMarshalling
{
    Valdi::SimpleExceptionTracker exceptionTracker;
    [self marshallStringKeyedMap:@{@"a" : @1, @2 : @3} exceptionTracker:exceptionTracker];
    XCTAssertFalse((bool)exceptionTracker);
    exceptionTracker.clearError();
}

@end
