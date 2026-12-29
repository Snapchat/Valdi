#include "JSBridgeTestFixture.hpp"
#include "JSIntegrationTestsUtils.hpp"
#include "valdi/runtime/JavaScript/JavaScriptLiteralFactoryCache.hpp"
#include "valdi_core/cpp/Utils/ValueArray.hpp"
#include "valdi_core/cpp/Utils/ValueMap.hpp"

#include <gtest/gtest.h>

#include <algorithm>

using namespace Valdi;

namespace ValdiTest {

namespace {

constexpr const char* kDescribeSource = R"JS((function describe(value) {
    if (value === null) {
        return 'null';
    }
    var type = typeof value;
    if (type === 'object') {
        if (Array.isArray(value)) {
            return '[' + value.map(describe).join(',') + ']';
        }
        var proto = Object.getPrototypeOf(value) === Object.prototype ? 'P' : 'X';
        var forIn = [];
        for (var key in value) {
            forIn.push(key);
        }
        var own = Reflect.ownKeys(value).map(function(k) {
            var d = Object.getOwnPropertyDescriptor(value, k);
            return JSON.stringify(String(k)) + (d.enumerable ? 'e' : '') + (d.writable ? 'w' : '') +
                (d.configurable ? 'c' : '') + ':' + describe(d.value);
        });
        return proto + '{' + own.join(',') + '}' + JSON.stringify(forIn) + JSON.stringify(Object.keys(value));
    }
    if (type === 'string') {
        return JSON.stringify(value);
    }
    if (type === 'function') {
        return 'function';
    }
    return type + ':' + String(value);
}))JS";

StringBox key(std::string_view str) {
    return StringCache::getGlobal().makeString(str);
}

Value makeMap(const std::vector<StringBox>& keys, size_t seed) {
    auto map = makeShared<ValueMap>();
    for (size_t i = 0; i < keys.size(); i++) {
        switch ((i + seed) % 7) {
            case 0:
                (*map)[keys[i]] = Value(static_cast<double>(seed) + 0.5);
                break;
            case 1:
                (*map)[keys[i]] = Value(static_cast<int32_t>(seed * 3));
                break;
            case 2:
                (*map)[keys[i]] = Value((seed % 2) == 0);
                break;
            case 3:
                (*map)[keys[i]] = Value(key("s" + std::to_string(seed)));
                break;
            case 4:
                (*map)[keys[i]] = Value::undefined();
                break;
            case 5:
                (*map)[keys[i]] = Value(ValueArray::make({Value(1.0), Value(key("x")), Value()}));
                break;
            default: {
                auto nested = makeShared<ValueMap>();
                (*nested)[key("inner")] = Value(static_cast<double>(seed));
                (*nested)[key("flag")] = Value(true);
                (*map)[keys[i]] = Value(nested);
                break;
            }
        }
    }
    return Value(map);
}

std::vector<StringBox> makeKeys(const std::string& prefix, size_t count) {
    std::vector<StringBox> keys;
    for (size_t i = 0; i < count; i++) {
        keys.emplace_back(key(prefix + std::to_string(i)));
    }
    return keys;
}

JavaScriptLiteralFactoryCache::Options eagerOptions() {
    JavaScriptLiteralFactoryCache::Options options;
    options.untypedMapMinKeys = 0;
    options.promoteAfter = 2;
    return options;
}

struct ConversionResult {
    std::string description;
    std::string error;
};

ConversionResult convertAndDescribe(IJavaScriptContext& context, const Value& value) {
    JSExceptionTracker exceptionTracker(context);
    auto describeFn = context.evaluate(kDescribeSource, "describe.js", exceptionTracker);
    if (!exceptionTracker) {
        return {"", exceptionTracker.extractError().toString()};
    }
    auto jsValue = valueToJSValue(context, value, ReferenceInfoBuilder(), exceptionTracker);
    if (!exceptionTracker) {
        return {"", exceptionTracker.extractError().toString()};
    }
    JSFunctionCallContext callContext(context, &jsValue, 1, exceptionTracker);
    auto description = context.callObjectAsFunction(describeFn.get(), callContext);
    if (!exceptionTracker) {
        return {"", exceptionTracker.extractError().toString()};
    }
    auto str = context.valueToString(description.get(), exceptionTracker);
    return {str.slowToString(), exceptionTracker ? "" : exceptionTracker.extractError().toString()};
}

} // namespace

class MapLiteralFactoryTest : public JSBridgeTestFixture {
protected:
    struct Comparison {
        ConversionResult withoutFactory;
        ConversionResult withFactory;
        JavaScriptLiteralFactoryCache::Stats stats;
    };

    Comparison compare(const Value& value,
                       const JavaScriptLiteralFactoryCache::Options& options,
                       size_t conversions = 1) {
        Comparison comparison;
        JSContextWrapper wrapper(getJsBridge(), nullptr);
        wrapper.withContext([&](IJavaScriptContext& context, JSExceptionTracker& /*exceptionTracker*/) {
            EXPECT_EQ(nullptr, context.getLiteralFactoryCache());
            comparison.withoutFactory = convertAndDescribe(context, value);

            context.setLiteralFactoryCache(std::make_unique<JavaScriptLiteralFactoryCache>(context, options));
            for (size_t i = 0; i < conversions; i++) {
                comparison.withFactory = convertAndDescribe(context, value);
                EXPECT_EQ(comparison.withoutFactory.description, comparison.withFactory.description);
                EXPECT_EQ(comparison.withoutFactory.error, comparison.withFactory.error);
            }
            comparison.stats = context.getLiteralFactoryCache()->getStats();
            context.setLiteralFactoryCache(nullptr);
        });
        return comparison;
    }
};

TEST_P(MapLiteralFactoryTest, repeatedShapeMatchesGenericConversion) {
    auto keys = makeKeys("feature_", 10);
    auto array = ValueArray::make(50);
    for (size_t i = 0; i < 50; i++) {
        array->emplace(i, makeMap(keys, i));
    }

    auto result = compare(Value(array), eagerOptions());

    ASSERT_EQ("", result.withoutFactory.error);
    ASSERT_NE("", result.withoutFactory.description);
    ASSERT_FALSE(result.stats.disabled);
    ASSERT_GE(result.stats.compiles, 1u);
    // Nested maps share one key sequence too, so both shapes get a factory.
    ASSERT_LE(result.stats.compiles, 2u);
    ASSERT_GE(result.stats.hits, 48u);
}

TEST_P(MapLiteralFactoryTest, mixedShapesMatchGenericConversion) {
    std::vector<std::vector<StringBox>> shapes;
    for (size_t s = 0; s < 10; s++) {
        shapes.emplace_back(makeKeys("shape" + std::to_string(s) + "_", 5 + s));
    }
    auto array = ValueArray::make(200);
    for (size_t i = 0; i < 200; i++) {
        array->emplace(i, makeMap(shapes[i % shapes.size()], i));
    }

    auto options = eagerOptions();
    options.untypedMapMinKeys = 5;
    auto result = compare(Value(array), options);

    ASSERT_EQ("", result.withoutFactory.error);
    ASSERT_EQ(10u, result.stats.compiles);
    ASSERT_EQ(180u, result.stats.hits);
}

TEST_P(MapLiteralFactoryTest, keySetsInsertedInTwoOrdersMatchGenericConversion) {
    std::vector<StringBox> forwards;
    for (char c = 'a'; c <= 'h'; c++) {
        forwards.emplace_back(key(std::string(1, c)));
    }
    std::vector<StringBox> backwards(forwards.rbegin(), forwards.rend());
    auto array = ValueArray::make(40);
    for (size_t i = 0; i < 20; i++) {
        array->emplace(i, makeMap(forwards, i));
        array->emplace(20 + i, makeMap(backwards, i));
    }

    auto result = compare(Value(array), eagerOptions());

    ASSERT_EQ("", result.withoutFactory.error);
    ASSERT_FALSE(result.stats.disabled);
    ASSERT_GE(result.stats.compiles, 1u);
}

TEST_P(MapLiteralFactoryTest, oneKeySetInManyIterationOrdersGetsOneFactoryPerOrder) {
    std::vector<StringBox> keys = {key("zeta"), key("alpha"), key("mid"), key("beta"), key("omega"), key("kappa")};
    std::vector<std::string> orders;
    auto array = ValueArray::make(36);
    for (size_t i = 0; i < 36; i++) {
        auto map = makeShared<ValueMap>();
        map->reserve(size_t(8) << (i % 6));
        for (size_t j = 0; j < keys.size(); j++) {
            (*map)[keys[j]] = Value(static_cast<double>(i * 10 + j));
        }
        std::string order;
        for (const auto& it : *map) {
            order += it.first.toStringView();
            order += ',';
        }
        if (std::find(orders.begin(), orders.end(), order) == orders.end()) {
            orders.push_back(order);
        }
        array->emplace(i, Value(map));
    }
    ASSERT_GE(orders.size(), 2u);

    auto result = compare(Value(array), eagerOptions());

    ASSERT_EQ("", result.withoutFactory.error);
    ASSERT_FALSE(result.stats.disabled);
    ASSERT_EQ(orders.size(), result.stats.compiles);
}

TEST_P(MapLiteralFactoryTest, uniqueKeysNeverCompileAndBypass) {
    auto array = ValueArray::make(300);
    for (size_t i = 0; i < 300; i++) {
        array->emplace(i, makeMap(makeKeys("unique" + std::to_string(i) + "_", 8), i));
    }

    auto options = eagerOptions();
    options.untypedMapMinKeys = 3;
    options.windowSize = 32;
    auto result = compare(Value(array), options);

    ASSERT_EQ("", result.withoutFactory.error);
    ASSERT_EQ(0u, result.stats.compiles);
    ASSERT_EQ(0u, result.stats.hits);
    ASSERT_GE(result.stats.bypassedWindows, 1u);
}

TEST_P(MapLiteralFactoryTest, bypassStopsCreatingFactoriesAndRecovers) {
    auto repeated = makeKeys("repeated_", 8);
    auto array = ValueArray::make(64 + 40);
    size_t index = 0;
    for (size_t i = 0; i < 64; i++) {
        array->emplace(index++, makeMap(makeKeys("noise" + std::to_string(i) + "_", 8), i));
    }
    for (size_t i = 0; i < 40; i++) {
        array->emplace(index++, makeMap(repeated, i));
    }

    auto options = eagerOptions();
    options.untypedMapMinKeys = 3;
    options.windowSize = 16;
    options.bypassWindows = 1;
    auto result = compare(Value(array), options);

    ASSERT_EQ("", result.withoutFactory.error);
    ASSERT_GE(result.stats.bypassedWindows, 1u);
    // The repeated shape still gets a factory once the bypass window is over.
    ASSERT_GE(result.stats.compiles, 1u);
    ASSERT_GT(result.stats.hits, 0u);
}

TEST_P(MapLiteralFactoryTest, keysNeedingEscapingMatchGenericConversion) {
    std::vector<StringBox> keys = {key("a\"b"),
                                   key("a\\b"),
                                   key("line\nbreak\ttab\r"),
                                   key("\x01\x1f\x7f"),
                                   key("caf\xc3\xa9"),
                                   key("\xe6\x97\xa5\xe6\x9c\xac"),
                                   key("\xf0\x9f\x98\x80"),
                                   key("\xe2\x80\xa8\xe2\x80\xa9"),
                                   key("class"),
                                   key("function"),
                                   key("return"),
                                   key("constructor"),
                                   key("toString"),
                                   key("hasOwnProperty"),
                                   key("1"),
                                   key("01"),
                                   key("-1"),
                                   key("1.5"),
                                   key("4294967294"),
                                   key("4294967295"),
                                   key("1e3"),
                                   key(""),
                                   key(" "),
                                   key("__proto__x"),
                                   key("$"),
                                   key("</script>"),
                                   key("a b")};
    auto array = ValueArray::make(6);
    for (size_t i = 0; i < 6; i++) {
        array->emplace(i, makeMap(keys, i));
    }

    auto options = eagerOptions();
    options.untypedMapMinKeys = 8;
    auto result = compare(Value(array), options);

    ASSERT_EQ("", result.withoutFactory.error);
    ASSERT_EQ(1u, result.stats.compiles);
    ASSERT_EQ(4u, result.stats.hits);
}

TEST_P(MapLiteralFactoryTest, unsupportedKeysUseGenericConversion) {
    std::vector<std::vector<StringBox>> keySets = {
        {key("__proto__"), key("a"), key("b")},
        {key(std::string_view("nul\0key", 7)), key("a"), key("b")},
    };
    if (!isJSCore()) {
        // The generic path already crashes on JavaScriptCore for keys that are not valid UTF-8.
        keySets.push_back({key("bad\xff"), key("a"), key("b")});
        keySets.push_back({key("\xed\xa0\x80"), key("a"), key("b")});
        keySets.push_back({key("\xc0\xaf"), key("a"), key("b")});
    }
    for (const auto& keys : keySets) {
        auto array = ValueArray::make(6);
        for (size_t i = 0; i < 6; i++) {
            auto map = makeShared<ValueMap>();
            for (size_t j = 0; j < keys.size(); j++) {
                (*map)[keys[j]] = Value(static_cast<double>(i + j));
            }
            array->emplace(i, Value(map));
        }

        auto result = compare(Value(array), eagerOptions());

        ASSERT_EQ("", result.withoutFactory.error);
        ASSERT_EQ(0u, result.stats.compiles);
        ASSERT_FALSE(result.stats.disabled);
    }
}

TEST_P(MapLiteralFactoryTest, emptyAndSmallMapsUseGenericConversion) {
    auto array = ValueArray::make(20);
    for (size_t i = 0; i < 10; i++) {
        array->emplace(i, Value(makeShared<ValueMap>()));
    }
    auto small = makeKeys("small_", 3);
    for (size_t i = 10; i < 20; i++) {
        array->emplace(i, makeMap(small, i));
    }

    JavaScriptLiteralFactoryCache::Options options;
    options.untypedMapMinKeys = 4;
    auto result = compare(Value(array), options);

    ASSERT_EQ("", result.withoutFactory.error);
    ASSERT_EQ(0u, result.stats.lookups);
    ASSERT_EQ(0u, result.stats.compiles);
}

TEST_P(MapLiteralFactoryTest, emptyMapsWithZeroMinimumMatch) {
    auto array = ValueArray::make(10);
    for (size_t i = 0; i < 10; i++) {
        array->emplace(i, Value(makeShared<ValueMap>()));
    }

    auto result = compare(Value(array), eagerOptions());

    ASSERT_EQ("", result.withoutFactory.error);
    ASSERT_EQ(1u, result.stats.compiles);
}

TEST_P(MapLiteralFactoryTest, mapsOverTheKeyLimitUseGenericConversion) {
    auto keys = makeKeys("wide_", 70);
    auto array = ValueArray::make(8);
    for (size_t i = 0; i < 8; i++) {
        array->emplace(i, makeMap(keys, i));
    }

    auto options = eagerOptions();
    options.untypedMapMinKeys = 8;
    auto result = compare(Value(array), options);

    ASSERT_EQ("", result.withoutFactory.error);
    ASSERT_EQ(0u, result.stats.lookups);
}

TEST_P(MapLiteralFactoryTest, mapsAtTheKeyLimitUseFactory) {
    auto keys = makeKeys("wide_", 64);
    auto array = ValueArray::make(8);
    for (size_t i = 0; i < 8; i++) {
        array->emplace(i, makeMap(keys, i));
    }

    auto options = eagerOptions();
    options.untypedMapMinKeys = 8;
    auto result = compare(Value(array), options);

    ASSERT_EQ("", result.withoutFactory.error);
    ASSERT_EQ(1u, result.stats.compiles);
    ASSERT_EQ(6u, result.stats.hits);
}

TEST_P(MapLiteralFactoryTest, evictsLeastRecentlyUsedFactory) {
    std::vector<std::vector<StringBox>> shapes = {
        makeKeys("evictA_", 4), makeKeys("evictB_", 4), makeKeys("evictC_", 4)};
    auto array = ValueArray::make(60);
    for (size_t i = 0; i < 60; i++) {
        array->emplace(i, makeMap(shapes[(i / 5) % shapes.size()], i));
    }

    auto options = eagerOptions();
    options.untypedMapMinKeys = 4;
    options.capacity = 2;
    auto result = compare(Value(array), options);

    ASSERT_EQ("", result.withoutFactory.error);
    ASSERT_LE(result.stats.size, 2u);
    ASSERT_GE(result.stats.evictions, 1u);
    ASSERT_GE(result.stats.compiles, 3u);
}

TEST_P(MapLiteralFactoryTest, evictionBetweenLookupAndFactoryCallMatchesGenericConversion) {
    auto outerKeys = makeKeys("outerA_", 5);
    auto innerKeys = makeKeys("innerB_", 5);
    auto array = ValueArray::make(10);
    for (size_t i = 0; i < 10; i++) {
        auto outer = makeShared<ValueMap>();
        for (size_t j = 0; j < outerKeys.size(); j++) {
            auto inner = makeShared<ValueMap>();
            for (size_t k = 0; k < innerKeys.size(); k++) {
                (*inner)[innerKeys[k]] = Value(static_cast<double>(i * 100 + j * 10 + k));
            }
            (*outer)[outerKeys[j]] = Value(inner);
        }
        array->emplace(i, Value(outer));
    }

    auto options = eagerOptions();
    options.capacity = 1;
    options.promoteAfter = 1;
    auto result = compare(Value(array), options);

    ASSERT_EQ("", result.withoutFactory.error);
    ASSERT_FALSE(result.stats.disabled);
    ASSERT_GT(result.stats.evictions, 0u);
}

TEST_P(MapLiteralFactoryTest, factoryCallThatThrowsMatchesGenericConversion) {
    auto keys = makeKeys("throwing_", 6);
    auto array = ValueArray::make(20);
    for (size_t i = 0; i < 20; i++) {
        array->emplace(i, makeMap(keys, i));
    }

    auto options = eagerOptions();
    options.transformSourceForTesting = [](const std::string& /*source*/) {
        return std::string("(function(){ throw new Error('boom'); })");
    };
    auto result = compare(Value(array), options, 2);

    ASSERT_EQ("", result.withoutFactory.error);
    ASSERT_FALSE(result.stats.disabled);
    ASSERT_GE(result.stats.compiles, 1u);
    ASSERT_GE(result.stats.hits, 1u);
}

TEST_P(MapLiteralFactoryTest, compileFailureFallsBackPermanently) {
    auto keys = makeKeys("failing_", 8);
    auto array = ValueArray::make(20);
    for (size_t i = 0; i < 20; i++) {
        array->emplace(i, makeMap(keys, i));
    }

    auto options = eagerOptions();
    options.failCompileForTesting = true;
    auto result = compare(Value(array), options, 2);

    ASSERT_EQ("", result.withoutFactory.error);
    ASSERT_TRUE(result.stats.disabled);
    ASSERT_EQ(0u, result.stats.compiles);
    ASSERT_EQ(0u, result.stats.hits);
    ASSERT_EQ(0u, result.stats.size);
}

TEST_P(MapLiteralFactoryTest, valueConversionErrorsMatchGenericConversion) {
    auto keys = makeKeys("err_", 8);
    auto array = ValueArray::make(6);
    for (size_t i = 0; i < 5; i++) {
        array->emplace(i, makeMap(keys, i));
    }
    auto failing = makeMap(keys, 5);
    failing.getMapRef()->operator[](keys[3]) = Value(Error("conversion failure"));
    array->emplace(5, failing);

    auto result = compare(Value(array), eagerOptions());

    ASSERT_NE("", result.withoutFactory.error);
    ASSERT_GE(result.stats.hits, 1u);
}

TEST_P(MapLiteralFactoryTest, configFlagControlsCache) {
    auto valdiContext = makeShared<Context>(1, strongSmallRef(&ConsoleLogger::getLogger()));
    auto taskScheduler = makeShared<TaskSchedulerImpl>(nullptr, valdiContext);

    for (bool enabled : {false, true}) {
        auto context = getJsBridge()->createJsContext(taskScheduler.get(), ConsoleLogger::getLogger());
        taskScheduler->jsContext = context.get();
        {
            JSEntry jsEntry(*context, valdiContext);
            IJavaScriptContextConfig config;
            ASSERT_FALSE(config.enableLiteralFactory);
            config.enableLiteralFactory = enabled;
            context->initialize(config, jsEntry.exceptionTracker);
            jsEntry.checkException();

            auto* cache = context->getLiteralFactoryCache();
            ASSERT_EQ(enabled, cache != nullptr);
            if (cache != nullptr) {
                JavaScriptLiteralFactoryCache::Options defaults;
                ASSERT_EQ(defaults.untypedMapMinKeys, cache->getOptions().untypedMapMinKeys);
                ASSERT_EQ(defaults.maxKeys, cache->getOptions().maxKeys);
            }

            auto keys = makeKeys("config_", 12);
            for (size_t i = 0; i < 8; i++) {
                auto jsValue =
                    valueToJSValue(*context, makeMap(keys, i), ReferenceInfoBuilder(), jsEntry.exceptionTracker);
                jsEntry.checkException();
            }
            if (cache != nullptr) {
                ASSERT_EQ(1u, cache->getStats().compiles);
            }
        }
        taskScheduler->jsContext = nullptr;
        context = nullptr;
    }
    taskScheduler->taskQueue->dispose();
}

TEST(MapLiteralFactorySource, quotesAndEscapesKeys) {
    auto source = JavaScriptLiteralFactoryCache::makeFactorySource(
        {key("a"), key("b\"c\\d"), key("\n"), key("\xc3\xa9"), key("\xf0\x9f\x98\x80")});
    ASSERT_TRUE(source.has_value());
    ASSERT_EQ(
        R"JS((function(a0,a1,a2,a3,a4){return {"a":a0,"b\"c\\d":a1,"\u000a":a2,"\u00e9":a3,"\ud83d\ude00":a4};}))JS",
        source.value());

    ASSERT_EQ("(function(){return {};})", JavaScriptLiteralFactoryCache::makeFactorySource({}).value());
    ASSERT_FALSE(JavaScriptLiteralFactoryCache::makeFactorySource({key("__proto__")}).has_value());
    ASSERT_FALSE(
        JavaScriptLiteralFactoryCache::makeFactorySource({key(std::string_view("a\0b", 3))}).has_value());
    ASSERT_FALSE(JavaScriptLiteralFactoryCache::makeFactorySource({key("\xe2\x82")}).has_value());
    ASSERT_FALSE(JavaScriptLiteralFactoryCache::makeFactorySource({key("\xf4\x90\x80\x80")}).has_value());
}

INSTANTIATE_TEST_SUITE_P(MapLiteralFactoryTests,
                         MapLiteralFactoryTest,
                         ::testing::Values(JavaScriptEngineTestCase::QuickJS,
                                           JavaScriptEngineTestCase::JSCore,
                                           JavaScriptEngineTestCase::Hermes),
                         PrintJavaScriptEngineType());

} // namespace ValdiTest
