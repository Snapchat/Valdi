#include "JSBridgeTestFixture.hpp"
#include "JSIntegrationTestsUtils.hpp"

#include "valdi/runtime/JavaScript/JavaScriptLiteralFactoryCache.hpp"
#include "valdi/runtime/ValdiRuntimeTweaks.hpp"
#include "valdi_core/cpp/Schema/ValueSchema.hpp"
#include "valdi_core/cpp/Utils/FlatMap.hpp"
#include "valdi_core/cpp/Utils/ValueArray.hpp"
#include "valdi_core/cpp/Utils/ValueFunctionWithCallable.hpp"
#include "valdi_core/cpp/Utils/ValueMap.hpp"
#include "valdi_core/cpp/Utils/ValueTypedObject.hpp"
#include "valdi_core/cpp/Utils/ValueTypedProxyObject.hpp"

#include <gtest/gtest.h>
#include <set>

using namespace Valdi;

namespace ValdiTest {

namespace {

constexpr const char* kDescribeSource = R"JS((function() {
    function describe(v, depth, sortKeys) {
        if (v === undefined) return 'undefined';
        if (v === null) return 'null';
        var t = typeof v;
        if (t === 'function') return 'function';
        if (t !== 'object') return t + ':' + String(v);
        if (depth > 4) return 'object';
        var proto = Object.getPrototypeOf(v);
        var protoName = proto === Object.prototype ? 'Object.prototype'
            : proto === Array.prototype ? 'Array.prototype'
            : proto === null ? 'null' : 'other';
        var parts = [];
        var keys = Reflect.ownKeys(v);
        if (sortKeys) keys.sort();
        for (var i = 0; i < keys.length; i++) {
            var k = keys[i];
            var d = Object.getOwnPropertyDescriptor(v, k);
            var flags = (d.enumerable ? 'e' : '-') + (d.writable ? 'w' : '-') + (d.configurable ? 'c' : '-') +
                ('get' in d && d.get !== undefined ? 'g' : '') + ('set' in d && d.set !== undefined ? 's' : '');
            parts.push(JSON.stringify(String(k)) + '[' + flags + ']=' + describe(d.value, depth + 1, sortKeys));
        }
        var forIn = [];
        for (var key in v) forIn.push(key);
        var ownKeys = Object.keys(v);
        if (sortKeys) {
            forIn.sort();
            ownKeys.sort();
        }
        return '{' + protoName + '|' + Object.isExtensible(v) + '|' + parts.join(',') + '|forin:' +
            JSON.stringify(forIn) + '|json:' + JSON.stringify(ownKeys) + '}';
    }
    return function(v, sortKeys) { return describe(v, 0, sortKeys); };
})())JS";

Valdi::IJavaScriptContextConfig makeConfig(bool enableLiteralFactory) {
    Valdi::IJavaScriptContextConfig config;
    config.enableLiteralFactory = enableLiteralFactory;
    return config;
}

JavaScriptLiteralFactoryCache::Options eagerOptions() {
    JavaScriptLiteralFactoryCache::Options options;
    options.untypedMapMinKeys = 0;
    options.typedMapFieldMinKeys = 0;
    options.typedObjectMinKeys = 0;
    options.promoteAfter = 1;
    return options;
}


Ref<ClassSchema> makeClass(const char* name, std::vector<ClassPropertySchema> properties) {
    return ValueSchema::cls(StringBox::fromCString(name), false, properties.data(), properties.size())
        .getClassRef();
}

class TestProxyObject : public ValueTypedProxyObject {
public:
    explicit TestProxyObject(const Ref<ValueTypedObject>& typedObject) : ValueTypedProxyObject(typedObject) {}

    std::string_view getType() const final {
        return "Test Proxy";
    }
};

class ObjectLiteralFactoryFixture : public JSBridgeTestFixture {
protected:
    JSContextWrapper createWrapper(bool enableLiteralFactory) {
        return JSContextWrapper(getJsBridge(), nullptr, makeConfig(enableLiteralFactory));
    }

    static void installCache(JSContextWrapper& wrapper, const JavaScriptLiteralFactoryCache::Options& options) {
        wrapper.withContext([&](IJavaScriptContext& context, JSExceptionTracker& /*exceptionTracker*/) {
            context.setLiteralFactoryCache(std::make_unique<JavaScriptLiteralFactoryCache>(context, options));
        });
    }

    static JavaScriptLiteralFactoryCache::Stats getStats(JSContextWrapper& wrapper) {
        JavaScriptLiteralFactoryCache::Stats stats;
        wrapper.withContext([&](IJavaScriptContext& context, JSExceptionTracker& /*exceptionTracker*/) {
            if (context.getLiteralFactoryCache() != nullptr) {
                stats = context.getLiteralFactoryCache()->getStats();
            }
        });
        return stats;
    }

    static std::vector<std::string> describeAll(JSContextWrapper& wrapper,
                                                const std::vector<Value>& values,
                                                bool sortKeys = false) {
        std::vector<std::string> out;
        wrapper.withContext([&](IJavaScriptContext& context, JSExceptionTracker& exceptionTracker) {
            auto describe = context.evaluate(kDescribeSource, "describe.js", exceptionTracker);
            if (!exceptionTracker) {
                return;
            }
            for (const auto& value : values) {
                JSValueRef arguments[2];
                arguments[0] = valueToJSValue(context, value, ReferenceInfoBuilder(), exceptionTracker);
                if (!exceptionTracker) {
                    return;
                }
                arguments[1] = context.newBool(sortKeys);
                JSFunctionCallContext callContext(context, arguments, 2, exceptionTracker);
                auto description = context.callObjectAsFunction(describe.get(), callContext);
                if (!exceptionTracker) {
                    return;
                }
                out.emplace_back(context.valueToString(description.get(), exceptionTracker).slowToString());
            }
        });
        return out;
    }

    std::vector<std::string> describeWithoutFactory(const std::vector<Value>& values, bool sortKeys = false) {
        auto wrapper = createWrapper(false);
        return describeAll(wrapper, values, sortKeys);
    }

    void expectSameAsFlagOff(const std::vector<Value>& values, bool expectFactory) {
        auto expected = describeWithoutFactory(values);
        auto wrapper = createWrapper(true);
        installCache(wrapper, eagerOptions());
        auto actual = describeAll(wrapper, values);
        ASSERT_EQ(values.size(), expected.size());
        ASSERT_EQ(expected, actual);
        auto stats = getStats(wrapper);
        ASSERT_FALSE(stats.disabled);
        if (expectFactory) {
            ASSERT_GE(stats.objectFactoryCompiles, 1u);
        } else {
            ASSERT_EQ(0u, stats.objectFactoryCompiles);
        }
    }

    static Ref<ClassSchema> mixedClass() {
        auto inner = makeClass("Inner",
                               {ClassPropertySchema(STRING_LITERAL("x"), ValueSchema::doublePrecision()),
                                ClassPropertySchema(STRING_LITERAL("label"), ValueSchema::string())});
        return makeClass(
            "Mixed",
            {ClassPropertySchema(STRING_LITERAL("d"), ValueSchema::doublePrecision()),
             ClassPropertySchema(STRING_LITERAL("i"), ValueSchema::integer()),
             ClassPropertySchema(STRING_LITERAL("b"), ValueSchema::boolean()),
             ClassPropertySchema(STRING_LITERAL("s"), ValueSchema::string()),
             ClassPropertySchema(STRING_LITERAL("optString"), ValueSchema::optional(ValueSchema::string())),
             ClassPropertySchema(STRING_LITERAL("optDouble"), ValueSchema::optional(ValueSchema::doublePrecision())),
             ClassPropertySchema(STRING_LITERAL("arr"), ValueSchema::array(ValueSchema::doublePrecision())),
             ClassPropertySchema(STRING_LITERAL("untyped"), ValueSchema::untyped()),
             ClassPropertySchema(STRING_LITERAL("fn"),
                                 ValueSchema::optional(ValueSchema::function(ValueSchema::voidType(), {}))),
             ClassPropertySchema(STRING_LITERAL("inner"), ValueSchema::optional(ValueSchema::cls(inner)))});
    }

    static Value makeMixed(const Ref<ClassSchema>& schema, int seed, bool fillOptionals) {
        auto innerSchema = schema->getProperty(9).schema.asNonOptional().getClassRef();
        auto object = ValueTypedObject::make(schema);
        object->setProperty(0, Value(seed + 0.5));
        object->setProperty(1, Value(static_cast<int32_t>(seed)));
        object->setProperty(2, Value(seed % 2 == 0));
        object->setProperty(3, Value(StringBox::fromString(std::to_string(seed))));
        auto arr = ValueArray::make(2);
        arr->emplace(0, Value(1.0 * seed));
        arr->emplace(1, Value(2.0 * seed));
        object->setProperty(6, Value(arr));
        auto map = makeShared<ValueMap>();
        (*map)[STRING_LITERAL("k")] = Value(seed);
        object->setProperty(7, Value(map));
        if (fillOptionals) {
            object->setProperty(4, Value(STRING_LITERAL("opt")));
            object->setProperty(5, Value(-0.0));
            object->setProperty(
                8, Value(makeShared<ValueFunctionWithCallable>([](const ValueFunctionCallContext&) -> Value {
                    return Value::undefined();
                })));
            auto inner = ValueTypedObject::make(innerSchema);
            inner->setProperty(0, Value(3.25));
            inner->setProperty(1, Value(STRING_LITERAL("inner")));
            object->setProperty(9, Value(inner));
        }
        return Value(object);
    }
};

TEST_P(ObjectLiteralFactoryFixture, matchesFlagOffForMixedTypes) {
    auto schema = mixedClass();
    std::vector<Value> values;
    for (int i = 0; i < 6; i++) {
        values.emplace_back(makeMixed(schema, i, i % 2 == 0));
    }
    expectSameAsFlagOff(values, true);
}

TEST_P(ObjectLiteralFactoryFixture, keepsOptionalFieldsAsUndefinedOwnProperties) {
    auto schema = mixedClass();
    auto wrapper = createWrapper(true);
    installCache(wrapper, eagerOptions());
    auto actual = describeAll(wrapper, {makeMixed(schema, 1, false)});
    ASSERT_EQ(1u, getStats(wrapper).objectFactoryCompiles);
    ASSERT_EQ(1u, actual.size());
    ASSERT_NE(std::string::npos, actual[0].find("\"optString\"[ewc]=undefined")) << actual[0];
    ASSERT_NE(std::string::npos, actual[0].find("\"inner\"[ewc]=undefined")) << actual[0];
    ASSERT_NE(std::string::npos, actual[0].find("{Object.prototype|true|\"d\"[ewc]=number:1.5")) << actual[0];
}

TEST_P(ObjectLiteralFactoryFixture, matchesFlagOffForPropertyNamesNeedingEscaping) {
    std::vector<std::string> names = {"plain",
                                      "with\"quote",
                                      "with'single",
                                      "back\\slash",
                                      "trailing\\",
                                      "new\nline",
                                      "tab\tchar",
                                      "\x7f",
                                      "caf\xc3\xa9",
                                      "emoji\xf0\x9f\x98\x80",
                                      "line\xe2\x80\xa8sep",
                                      "para\xe2\x80\xa9sep",
                                      "",
                                      " ",
                                      "class",
                                      "return",
                                      "function",
                                      "this",
                                      "constructor",
                                      "toString",
                                      "hasOwnProperty",
                                      "valueOf",
                                      "__defineGetter__",
                                      "0",
                                      "1",
                                      "10",
                                      "01",
                                      "-1",
                                      "1e3",
                                      "1.5",
                                      "4294967294",
                                      "4294967295",
                                      "NaN",
                                      "Infinity",
                                      "}",
                                      "${x}",
                                      "a0",
                                      "</script>"};
    std::vector<ClassPropertySchema> properties;
    for (const auto& name : names) {
        properties.emplace_back(StringBox::fromString(name), ValueSchema::doublePrecision());
    }
    auto schema = ValueSchema::cls(STRING_LITERAL("Escapes"), false, properties.data(), properties.size())
                      .getClassRef();
    std::vector<Value> values;
    for (int seed = 0; seed < 3; seed++) {
        auto object = ValueTypedObject::make(schema);
        for (size_t i = 0; i < names.size(); i++) {
            object->setProperty(i, Value(static_cast<double>(seed * 100 + i)));
        }
        values.emplace_back(object);
    }
    expectSameAsFlagOff(values, true);
}

TEST_P(ObjectLiteralFactoryFixture, matchesFlagOffForProtoPropertyName) {
    auto withProto = makeClass("WithProto",
                               {ClassPropertySchema(STRING_LITERAL("a"), ValueSchema::doublePrecision()),
                                ClassPropertySchema(STRING_LITERAL("__proto__"), ValueSchema::untyped()),
                                ClassPropertySchema(STRING_LITERAL("b"), ValueSchema::doublePrecision())});
    auto protoTarget = makeShared<ValueMap>();
    (*protoTarget)[STRING_LITERAL("inherited")] = Value(1);
    expectSameAsFlagOff({Value(ValueTypedObject::make(withProto, {Value(1.0), Value(protoTarget), Value(2.0)})),
                         Value(ValueTypedObject::make(withProto, {Value(1.0), Value::undefined(), Value(2.0)}))},
                        false);
}

TEST_P(ObjectLiteralFactoryFixture, matchesFlagOffForDuplicatePropertyNames) {
    auto duplicate = makeClass("Duplicate",
                               {ClassPropertySchema(STRING_LITERAL("a"), ValueSchema::doublePrecision()),
                                ClassPropertySchema(STRING_LITERAL("a"), ValueSchema::doublePrecision())});
    expectSameAsFlagOff({Value(ValueTypedObject::make(duplicate, {Value(1.0), Value(2.0)}))}, true);
}

TEST_P(ObjectLiteralFactoryFixture, matchesFlagOffForEmptyClass) {
    expectSameAsFlagOff({Value(ValueTypedObject::make(makeClass("Empty", {})))}, false);
}

TEST_P(ObjectLiteralFactoryFixture, matchesFlagOffForInvalidUtf8PropertyName) {
    if (isJSCore()) {
        // JSStringCreateWithUTF8CString rejects invalid UTF-8, and the flag off path crashes on the result.
        GTEST_SKIP() << "flag off path crashes on invalid UTF-8 property names with JavaScriptCore";
    }
    auto invalidUtf8 = makeClass("InvalidUtf8",
                                 {ClassPropertySchema(StringBox::fromString(std::string("bad\xff")),
                                                      ValueSchema::doublePrecision())});
    expectSameAsFlagOff({Value(ValueTypedObject::make(invalidUtf8, {Value(1.0)}))}, false);
}

TEST_P(ObjectLiteralFactoryFixture, matchesFlagOffForNulInPropertyName) {
    auto withNul = makeClass("WithNul",
                             {ClassPropertySchema(StringBox::fromString(std::string("nul\0byte", 8)),
                                                  ValueSchema::doublePrecision()),
                              ClassPropertySchema(STRING_LITERAL("after"), ValueSchema::doublePrecision())});
    expectSameAsFlagOff({Value(ValueTypedObject::make(withNul, {Value(1.0), Value(2.0)}))}, false);
}

TEST_P(ObjectLiteralFactoryFixture, matchesFlagOffForManyFields) {
    for (size_t fieldsCount : {50, 255, 256, 257, 600}) {
        std::vector<ClassPropertySchema> properties;
        for (size_t i = 0; i < fieldsCount; i++) {
            properties.emplace_back(StringBox::fromString("field_" + std::to_string(i)),
                                    i % 3 == 0 ? ValueSchema::optional(ValueSchema::string())
                                               : ValueSchema::doublePrecision());
        }
        auto schema = ValueSchema::cls(STRING_LITERAL("Many"), false, properties.data(), properties.size())
                          .getClassRef();
        std::vector<Value> values;
        for (int seed = 0; seed < 2; seed++) {
            auto object = ValueTypedObject::make(schema);
            for (size_t i = 0; i < fieldsCount; i++) {
                if (i % 3 != 0) {
                    object->setProperty(i, Value(static_cast<double>(seed + i)));
                } else if (seed == 1) {
                    object->setProperty(i, Value(StringBox::fromString(std::to_string(i))));
                }
            }
            values.emplace_back(object);
        }
        expectSameAsFlagOff(values, fieldsCount <= 256);
    }
}

TEST_P(ObjectLiteralFactoryFixture, matchesFlagOffForInterfaceProxies) {
    auto schema = ValueSchema::cls(STRING_LITERAL("Listener"),
                                   true,
                                   {ClassPropertySchema(STRING_LITERAL("name"), ValueSchema::string()),
                                    ClassPropertySchema(STRING_LITERAL("count"), ValueSchema::doublePrecision())})
                      .getClassRef();
    auto proxy = makeShared<TestProxyObject>(
        ValueTypedObject::make(schema, {Value(STRING_LITERAL("listener")), Value(4.0)}));

    auto run = [&](bool enable) {
        auto wrapper = createWrapper(enable);
        if (enable) {
            installCache(wrapper, eagerOptions());
        }
        std::string result;
        wrapper.withContext([&](IJavaScriptContext& context, JSExceptionTracker& exceptionTracker) {
            auto first = valueToJSValue(context, Value(proxy), ReferenceInfoBuilder(), exceptionTracker);
            auto second = valueToJSValue(context, Value(proxy), ReferenceInfoBuilder(), exceptionTracker);
            auto describe = context.evaluate(kDescribeSource, "describe.js", exceptionTracker);
            JSFunctionCallContext callContext(context, &first, 1, exceptionTracker);
            auto description = context.callObjectAsFunction(describe.get(), callContext);
            auto back = jsValueToValue(context, first.get(), ReferenceInfoBuilder(), exceptionTracker);
            result = context.valueToString(description.get(), exceptionTracker).slowToString();
            result += context.isValueEqual(first.get(), second.get()) ? "|same" : "|different";
            result += back.getProxyObject() == proxy.get() ? "|unwrapped" : "|not-unwrapped";
        });
        return result;
    };

    auto expected = run(false);
    ASSERT_EQ(expected, run(true));
    ASSERT_NE(std::string::npos, expected.find("|same|unwrapped")) << expected;
}

TEST_P(ObjectLiteralFactoryFixture, compilesFactoryOncePerClassAfterRepeatedUse) {
    auto schema = mixedClass();
    auto wrapper = createWrapper(true);
    std::vector<Value> values;
    for (int i = 0; i < 20; i++) {
        values.emplace_back(makeMixed(schema, i, i % 2 == 0));
    }
    auto described = describeAll(wrapper, values);
    ASSERT_EQ(values.size(), described.size());
    // Only Mixed compiles with the default options; Inner has fewer fields than the minimum.
    ASSERT_EQ(1u, getStats(wrapper).objectFactoryCompiles);
    ASSERT_EQ(described, describeWithoutFactory(values));
}

TEST_P(ObjectLiteralFactoryFixture, doesNotCompileBeforeTheClassRepeats) {
    std::vector<ClassPropertySchema> properties;
    for (size_t i = 0; i < 5; i++) {
        properties.emplace_back(StringBox::fromString("f" + std::to_string(i)), ValueSchema::doublePrecision());
    }
    auto schema =
        ValueSchema::cls(STRING_LITERAL("Rare"), false, properties.data(), properties.size()).getClassRef();
    auto makeRare = [&](double seed) {
        return Value(ValueTypedObject::make(schema, {Value(seed), Value(seed), Value(seed), Value(seed), Value(seed)}));
    };
    auto wrapper = createWrapper(true);
    JavaScriptLiteralFactoryCache::Options defaults;
    for (size_t i = 1; i < defaults.promoteAfter; i++) {
        describeAll(wrapper, {makeRare(1.0 * i)});
        ASSERT_EQ(0u, getStats(wrapper).objectFactoryCompiles);
    }
    describeAll(wrapper, {makeRare(9.0)});
    ASSERT_EQ(1u, getStats(wrapper).objectFactoryCompiles);
}

TEST_P(ObjectLiteralFactoryFixture, classesBelowTheMinimumFieldCountUseGenericPath) {
    auto schema = makeClass("Small",
                            {ClassPropertySchema(STRING_LITERAL("a"), ValueSchema::doublePrecision()),
                             ClassPropertySchema(STRING_LITERAL("b"), ValueSchema::doublePrecision())});
    std::vector<Value> values;
    for (int i = 0; i < 10; i++) {
        values.emplace_back(ValueTypedObject::make(schema, {Value(1.0 * i), Value(2.0 * i)}));
    }
    auto wrapper = createWrapper(true);
    auto described = describeAll(wrapper, values);
    ASSERT_EQ(0u, getStats(wrapper).objectFactoryCompiles);
    ASSERT_EQ(described, describeWithoutFactory(values));
}

TEST_P(ObjectLiteralFactoryFixture, fallsBackPermanentlyWhenCompilationThrows) {
    auto options = eagerOptions();
    options.transformSourceForTesting = [](const std::string&) {
        return std::string("(globalThis.__factoryAttempts = (globalThis.__factoryAttempts || 0) + 1, "
                           "(function() { throw new Error('compilation unavailable'); })())");
    };
    auto schema = mixedClass();
    std::vector<Value> values;
    for (int i = 0; i < 10; i++) {
        values.emplace_back(makeMixed(schema, i, true));
    }
    auto wrapper = createWrapper(true);
    installCache(wrapper, options);
    auto described = describeAll(wrapper, values);
    ASSERT_EQ(values.size(), described.size());
    // The first failure disables literal factories for the whole context, so Inner never tries.
    ASSERT_EQ(Value(1), wrapper.evaluateScript("globalThis.__factoryAttempts"));
    ASSERT_TRUE(getStats(wrapper).disabled);
    ASSERT_EQ(described, describeWithoutFactory(values));
}

TEST_P(ObjectLiteralFactoryFixture, fallsBackWhenSourceDoesNotParse) {
    auto options = eagerOptions();
    options.transformSourceForTesting = [](const std::string& source) { return source + "{{"; };
    auto schema = mixedClass();
    std::vector<Value> values = {makeMixed(schema, 1, true), makeMixed(schema, 2, false)};
    auto wrapper = createWrapper(true);
    installCache(wrapper, options);
    auto described = describeAll(wrapper, values);
    ASSERT_EQ(values.size(), described.size());
    ASSERT_TRUE(getStats(wrapper).disabled);
    ASSERT_EQ(described, describeWithoutFactory(values));
}

TEST_P(ObjectLiteralFactoryFixture, fallsBackWhenFactoryIsNotAFunction) {
    auto options = eagerOptions();
    options.transformSourceForTesting = [](const std::string&) { return std::string("({})"); };
    auto schema = mixedClass();
    std::vector<Value> values = {makeMixed(schema, 3, true), makeMixed(schema, 4, false)};
    auto wrapper = createWrapper(true);
    installCache(wrapper, options);
    auto described = describeAll(wrapper, values);
    ASSERT_EQ(values.size(), described.size());
    ASSERT_TRUE(getStats(wrapper).disabled);
    ASSERT_EQ(described, describeWithoutFactory(values));
}

TEST_P(ObjectLiteralFactoryFixture, fallsBackWhenFactoryCallThrows) {
    auto options = eagerOptions();
    options.transformSourceForTesting = [](const std::string&) {
        return std::string("(function() { throw new Error('factory call failed'); })");
    };
    auto schema = mixedClass();
    std::vector<Value> values = {makeMixed(schema, 5, true), makeMixed(schema, 6, false)};
    auto wrapper = createWrapper(true);
    installCache(wrapper, options);
    auto described = describeAll(wrapper, values);
    ASSERT_EQ(values.size(), described.size());
    ASSERT_GE(getStats(wrapper).objectFactoryCompiles, 1u);
    ASSERT_EQ(described, describeWithoutFactory(values));
}

TEST_P(ObjectLiteralFactoryFixture, capsTheNumberOfObjectFactoriesPerContext) {
    std::vector<Ref<ClassSchema>> schemas;
    for (const char* name : {"CappedA", "CappedB", "CappedC"}) {
        std::vector<ClassPropertySchema> properties;
        for (size_t i = 0; i < 5; i++) {
            properties.emplace_back(StringBox::fromString(std::string(name) + "_f" + std::to_string(i)),
                                    ValueSchema::doublePrecision());
        }
        schemas.emplace_back(
            ValueSchema::cls(StringBox::fromCString(name), false, properties.data(), properties.size()).getClassRef());
    }
    std::vector<Value> values;
    for (int i = 0; i < 4; i++) {
        for (const auto& schema : schemas) {
            double seed = i;
            values.emplace_back(
                ValueTypedObject::make(schema, {Value(seed), Value(seed + 1), Value(seed + 2), Value(seed + 3), Value(seed + 4)}));
        }
    }
    auto expected = describeWithoutFactory(values);
    auto options = eagerOptions();
    options.maxObjectFactories = 2;
    auto wrapper = createWrapper(true);
    installCache(wrapper, options);
    auto actual = describeAll(wrapper, values);
    ASSERT_EQ(values.size(), expected.size());
    ASSERT_EQ(expected, actual);
    ASSERT_EQ(2u, getStats(wrapper).objectFactoryCompiles);
}

TEST_P(ObjectLiteralFactoryFixture, flagOffNeverCompilesFactory) {
    auto schema = mixedClass();
    auto wrapper = createWrapper(false);
    std::vector<Value> values;
    for (int i = 0; i < 8; i++) {
        values.emplace_back(makeMixed(schema, i, true));
    }
    auto described = describeAll(wrapper, values);
    ASSERT_EQ(values.size(), described.size());
    wrapper.withContext([&](IJavaScriptContext& context, JSExceptionTracker& /*exceptionTracker*/) {
        ASSERT_EQ(nullptr, context.getLiteralFactoryCache());
    });
}

TEST_P(ObjectLiteralFactoryFixture, factoryIsPerContext) {
    auto schema = makeClass("PerContext", {ClassPropertySchema(STRING_LITERAL("a"), ValueSchema::doublePrecision())});
    auto first = createWrapper(true);
    auto second = createWrapper(true);
    installCache(first, eagerOptions());
    installCache(second, eagerOptions());
    describeAll(first, {Value(ValueTypedObject::make(schema, {Value(1.0)}))});
    describeAll(second, {Value(ValueTypedObject::make(schema, {Value(2.0)}))});
    describeAll(first, {Value(ValueTypedObject::make(schema, {Value(3.0)}))});
    ASSERT_EQ(1u, getStats(first).objectFactoryCompiles);
    ASSERT_EQ(1u, getStats(second).objectFactoryCompiles);
}

TEST_P(ObjectLiteralFactoryFixture, propagatesPropertyMarshallingErrors) {
    auto schema = makeClass("Strict",
                            {ClassPropertySchema(STRING_LITERAL("a"), ValueSchema::doublePrecision()),
                             ClassPropertySchema(STRING_LITERAL("s"), ValueSchema::string())});
    auto run = [&](bool enable) {
        auto wrapper = createWrapper(enable);
        if (enable) {
            installCache(wrapper, eagerOptions());
        }
        std::string error;
        wrapper.withContext([&](IJavaScriptContext& context, JSExceptionTracker& exceptionTracker) {
            auto object = ValueTypedObject::make(schema, {Value(1.0), Value(makeShared<ValueMap>())});
            valueToJSValue(context, Value(object), ReferenceInfoBuilder(), exceptionTracker);
            if (!exceptionTracker) {
                error = exceptionTracker.extractError().toString();
            }
        });
        return error;
    };
    auto expected = run(false);
    ASSERT_FALSE(expected.empty());
    ASSERT_EQ(expected, run(true));
}

Ref<ClassSchema> subjectClass(const ValueSchema& featuresSchema) {
    return makeClass("Subject",
                     {ClassPropertySchema(STRING_LITERAL("subjectId"), ValueSchema::string()),
                      ClassPropertySchema(STRING_LITERAL("features"), featuresSchema)});
}

Value makeSubject(const Ref<ClassSchema>& schema, const std::string& id, const Ref<ValueMap>& features) {
    return Value(ValueTypedObject::make(schema, {Value(StringBox::fromString(id)), Value(features)}));
}

Ref<ValueMap> makeUntypedFeatures(const std::vector<std::string>& keys, int seed) {
    auto features = makeShared<ValueMap>();
    for (size_t i = 0; i < keys.size(); i++) {
        auto key = StringBox::fromString(keys[i]);
        switch ((i + seed) % 6) {
            case 0:
                (*features)[key] = Value(seed + 0.25);
                break;
            case 1:
                (*features)[key] = Value(seed % 2 == 0);
                break;
            case 2:
                (*features)[key] = Value(StringBox::fromString("v" + std::to_string(seed)));
                break;
            case 3:
                (*features)[key] = Value::undefined();
                break;
            case 4: {
                auto nested = makeShared<ValueMap>();
                (*nested)[STRING_LITERAL("n")] = Value(seed);
                (*features)[key] = Value(nested);
                break;
            }
            default:
                (*features)[key] = Value(ValueArray::make({Value(1.0), Value(STRING_LITERAL("x"))}));
                break;
        }
    }
    return features;
}

std::vector<std::string> numberedKeys(const std::string& prefix, size_t count) {
    std::vector<std::string> keys;
    for (size_t i = 0; i < count; i++) {
        keys.emplace_back(prefix + std::to_string(i));
    }
    return keys;
}

enum class KeyOrder { Native, Sorted };

class TypedMapLiteralFactoryFixture : public ObjectLiteralFactoryFixture {
protected:
    JavaScriptLiteralFactoryCache::Stats expectTypedMapsMatchFlagOff(const std::vector<Value>& values,
                                                                      const JavaScriptLiteralFactoryCache::Options& options,
                                                                      KeyOrder keyOrder = KeyOrder::Native) {
        auto sortKeys = keyOrder == KeyOrder::Sorted;
        auto expected = describeWithoutFactory(values, sortKeys);
        auto wrapper = createWrapper(true);
        installCache(wrapper, options);
        auto actual = describeAll(wrapper, values, sortKeys);
        EXPECT_EQ(values.size(), expected.size());
        EXPECT_EQ(expected, actual);
        return getStats(wrapper);
    }

    std::vector<std::string> featureKeysWithFactory(const std::vector<Value>& values,
                                                    const JavaScriptLiteralFactoryCache::Options& options) {
        std::vector<std::string> out;
        auto wrapper = createWrapper(true);
        installCache(wrapper, options);
        wrapper.withContext([&](IJavaScriptContext& context, JSExceptionTracker& exceptionTracker) {
            auto keysOf = context.evaluate(
                "(function(v) { return JSON.stringify(Object.keys(v.features)); })", "keys.js", exceptionTracker);
            if (!exceptionTracker) {
                return;
            }
            for (const auto& value : values) {
                auto js = valueToJSValue(context, value, ReferenceInfoBuilder(), exceptionTracker);
                if (!exceptionTracker) {
                    return;
                }
                JSFunctionCallContext callContext(context, &js, 1, exceptionTracker);
                auto keys = context.callObjectAsFunction(keysOf.get(), callContext);
                if (!exceptionTracker) {
                    return;
                }
                out.emplace_back(context.valueToString(keys.get(), exceptionTracker).slowToString());
            }
        });
        return out;
    }
};

Ref<ValueMap> makeFeaturesWithCapacity(const std::vector<std::string>& keys, size_t capacity, double seed) {
    auto features = makeShared<ValueMap>();
    features->reserve(capacity);
    for (size_t i = 0; i < keys.size(); i++) {
        (*features)[StringBox::fromString(keys[i])] = Value(seed * 100 + static_cast<double>(i));
    }
    return features;
}

std::string iterationOrder(const ValueMap& map) {
    std::string order;
    for (const auto& it : map) {
        order += it.first.toStringView();
        order += ',';
    }
    return order;
}

TEST_P(TypedMapLiteralFactoryFixture, untypedFeatureMapsMatchFlagOff) {
    auto schema = subjectClass(ValueSchema::map(ValueSchema::string(), ValueSchema::untyped()));
    auto keys = numberedKeys("feature_", 12);
    std::vector<Value> values;
    for (int i = 0; i < 30; i++) {
        values.emplace_back(makeSubject(schema, "user" + std::to_string(i), makeUntypedFeatures(keys, i)));
    }
    auto stats = expectTypedMapsMatchFlagOff(values, eagerOptions(), KeyOrder::Sorted);
    ASSERT_GE(stats.compiles, 1u);
    ASSERT_GE(stats.hits, 25u);
    ASSERT_FALSE(stats.disabled);
}

TEST_P(TypedMapLiteralFactoryFixture, defaultOptionsCompileTheSendToShape) {
    auto schema = subjectClass(ValueSchema::map(ValueSchema::string(), ValueSchema::untyped()));
    auto keys = numberedKeys("feature_", 10);
    std::vector<Value> values;
    for (int i = 0; i < 50; i++) {
        values.emplace_back(makeSubject(schema, "user" + std::to_string(i), makeUntypedFeatures(keys, 0)));
    }
    auto stats = expectTypedMapsMatchFlagOff(values, JavaScriptLiteralFactoryCache::Options(), KeyOrder::Sorted);
    // Subject has two fields, below the minimum, so only the features map shape compiles.
    ASSERT_EQ(1u, stats.compiles);
    ASSERT_EQ(0u, stats.objectFactoryCompiles);
    ASSERT_EQ(46u, stats.hits);
}

TEST_P(TypedMapLiteralFactoryFixture, typedValueMapsMatchFlagOff) {
    auto inner = makeClass("FeatureValue",
                           {ClassPropertySchema(STRING_LITERAL("score"), ValueSchema::doublePrecision()),
                            ClassPropertySchema(STRING_LITERAL("label"), ValueSchema::optional(ValueSchema::string()))});
    auto doubles = subjectClass(ValueSchema::map(ValueSchema::string(), ValueSchema::doublePrecision()));
    auto classes = subjectClass(ValueSchema::map(ValueSchema::string(), ValueSchema::cls(inner)));
    auto keys = numberedKeys("k", 6);
    std::vector<Value> values;
    for (int i = 0; i < 10; i++) {
        auto doubleFeatures = makeShared<ValueMap>();
        auto classFeatures = makeShared<ValueMap>();
        for (size_t j = 0; j < keys.size(); j++) {
            auto key = StringBox::fromString(keys[j]);
            (*doubleFeatures)[key] = Value(i * 10.0 + j);
            (*classFeatures)[key] = Value(ValueTypedObject::make(
                inner,
                {Value(i + 0.5), j % 2 == 0 ? Value(StringBox::fromString("l" + std::to_string(j))) : Value()}));
        }
        values.emplace_back(makeSubject(doubles, "d" + std::to_string(i), doubleFeatures));
        values.emplace_back(makeSubject(classes, "c" + std::to_string(i), classFeatures));
    }
    auto stats = expectTypedMapsMatchFlagOff(values, eagerOptions(), KeyOrder::Sorted);
    ASSERT_GE(stats.compiles, 1u);
    ASSERT_GE(stats.hits, 10u);
}

TEST_P(TypedMapLiteralFactoryFixture, mixedAndUniqueFeatureKeysMatchFlagOff) {
    auto schema = subjectClass(ValueSchema::map(ValueSchema::string(), ValueSchema::untyped()));
    std::vector<std::vector<std::string>> shapes = {
        numberedKeys("a", 5), numberedKeys("b", 7), numberedKeys("c", 9)};
    std::vector<Value> values;
    for (int i = 0; i < 30; i++) {
        values.emplace_back(makeSubject(schema, "m" + std::to_string(i), makeUntypedFeatures(shapes[i % 3], i)));
        values.emplace_back(makeSubject(
            schema, "u" + std::to_string(i), makeUntypedFeatures(numberedKeys("u" + std::to_string(i) + "_", 6), i)));
    }
    auto stats = expectTypedMapsMatchFlagOff(values, eagerOptions(), KeyOrder::Sorted);
    ASSERT_GE(stats.compiles, 3u);
    ASSERT_GE(stats.hits, 20u);
}

TEST_P(TypedMapLiteralFactoryFixture, unsupportedFeatureKeysMatchFlagOff) {
    auto schema = subjectClass(ValueSchema::map(ValueSchema::string(), ValueSchema::untyped()));
    std::vector<std::vector<std::string>> keySets = {
        {"__proto__", "a", "b"},
        {std::string("nul\0key", 7), "a", "b"},
    };
    if (!isJSCore()) {
        // The generic path already crashes on JavaScriptCore for keys that are not valid UTF-8.
        keySets.push_back({"bad\xff", "a", "b"});
    }
    for (const auto& keys : keySets) {
        std::vector<Value> values;
        for (int i = 0; i < 6; i++) {
            auto features = makeShared<ValueMap>();
            for (size_t j = 0; j < keys.size(); j++) {
                (*features)[StringBox::fromString(keys[j])] = Value(i + j * 1.0);
            }
            values.emplace_back(makeSubject(schema, "x" + std::to_string(i), features));
        }
        auto stats = expectTypedMapsMatchFlagOff(values, eagerOptions());
        ASSERT_FALSE(stats.disabled);
        ASSERT_EQ(0u, stats.hits);
    }
}

TEST_P(TypedMapLiteralFactoryFixture, emptyAndOversizedFeatureMapsMatchFlagOff) {
    auto schema = subjectClass(ValueSchema::map(ValueSchema::string(), ValueSchema::untyped()));
    auto wide = numberedKeys("w", 70);
    std::vector<Value> values;
    for (int i = 0; i < 6; i++) {
        values.emplace_back(makeSubject(schema, "e" + std::to_string(i), makeShared<ValueMap>()));
        values.emplace_back(makeSubject(schema, "w" + std::to_string(i), makeUntypedFeatures(wide, i)));
    }
    auto options = eagerOptions();
    options.untypedMapMinKeys = 2;
    auto stats = expectTypedMapsMatchFlagOff(values, options);
    ASSERT_EQ(0u, stats.hits);
}

TEST_P(TypedMapLiteralFactoryFixture, nonStringFeatureKeysStayOnTheGenericPath) {
    auto schema = subjectClass(ValueSchema::map(ValueSchema::integer(), ValueSchema::untyped()));
    std::vector<Value> values;
    for (int i = 0; i < 10; i++) {
        auto features = makeShared<ValueMap>();
        for (int j = 0; j < 6; j++) {
            (*features)[StringBox::fromString(std::to_string(j))] = Value(i * 10.0 + j);
        }
        values.emplace_back(makeSubject(schema, "n" + std::to_string(i), features));
    }
    auto convertEach = [&](JSContextWrapper& wrapper) {
        std::vector<std::string> errors;
        wrapper.withContext([&](IJavaScriptContext& context, JSExceptionTracker& exceptionTracker) {
            for (const auto& value : values) {
                valueToJSValue(context, value, ReferenceInfoBuilder(), exceptionTracker);
                errors.emplace_back(exceptionTracker ? "" : exceptionTracker.extractError().toString());
            }
        });
        return errors;
    };
    auto withoutFactory = createWrapper(false);
    auto expected = convertEach(withoutFactory);
    auto withFactory = createWrapper(true);
    installCache(withFactory, eagerOptions());
    ASSERT_EQ(values.size(), expected.size());
    ASSERT_EQ(expected, convertEach(withFactory));
    ASSERT_EQ(0u, getStats(withFactory).lookups);
}

TEST_P(TypedMapLiteralFactoryFixture, compileFailureFallsBackForFeatureMaps) {
    auto schema = subjectClass(ValueSchema::map(ValueSchema::string(), ValueSchema::untyped()));
    auto keys = numberedKeys("f", 8);
    std::vector<Value> values;
    for (int i = 0; i < 10; i++) {
        values.emplace_back(makeSubject(schema, "s" + std::to_string(i), makeUntypedFeatures(keys, i)));
    }
    auto options = eagerOptions();
    options.failCompileForTesting = true;
    auto stats = expectTypedMapsMatchFlagOff(values, options);
    ASSERT_TRUE(stats.disabled);
    ASSERT_EQ(0u, stats.hits);
}

TEST_P(TypedMapLiteralFactoryFixture, valueMarshallingErrorsMatchFlagOff) {
    auto schema = subjectClass(ValueSchema::map(ValueSchema::string(), ValueSchema::doublePrecision()));
    auto keys = numberedKeys("k", 6);
    auto run = [&](bool enable) {
        auto wrapper = createWrapper(enable);
        if (enable) {
            installCache(wrapper, eagerOptions());
        }
        std::string error;
        wrapper.withContext([&](IJavaScriptContext& context, JSExceptionTracker& exceptionTracker) {
            for (int i = 0; i < 4 && exceptionTracker; i++) {
                auto features = makeShared<ValueMap>();
                for (size_t j = 0; j < keys.size(); j++) {
                    (*features)[StringBox::fromString(keys[j])] = Value(1.0 * j);
                }
                if (i == 3) {
                    (*features)[StringBox::fromString(keys[2])] = Value(makeShared<ValueMap>());
                }
                auto js = valueToJSValue(context, makeSubject(schema, "e", features), ReferenceInfoBuilder(), exceptionTracker);
                (void)js;
            }
            if (!exceptionTracker) {
                error = exceptionTracker.extractError().toString();
            }
        });
        return error;
    };
    auto expected = run(false);
    ASSERT_FALSE(expected.empty());
    ASSERT_EQ(expected, run(true));
}

TEST_P(TypedMapLiteralFactoryFixture, oneKeySetInManyIterationOrdersSharesOneFactory) {
    auto schema = subjectClass(ValueSchema::map(ValueSchema::string(), ValueSchema::doublePrecision()));
    std::vector<std::string> keys = {"zeta", "alpha", "mid", "beta", "omega", "kappa"};
    std::vector<Value> values;
    std::set<std::string> orders;
    for (int i = 0; i < 24; i++) {
        auto features = makeFeaturesWithCapacity(keys, size_t(8) << (i % 6), i);
        orders.insert(iterationOrder(*features));
        values.emplace_back(makeSubject(schema, "s" + std::to_string(i), features));
    }
    ASSERT_GE(orders.size(), 2u);

    auto stats = expectTypedMapsMatchFlagOff(values, eagerOptions(), KeyOrder::Sorted);
    ASSERT_FALSE(stats.disabled);
    ASSERT_EQ(1u, stats.compiles);
    ASSERT_EQ(24u, stats.lookups);
    ASSERT_EQ(22u, stats.hits);

    auto featureKeys = featureKeysWithFactory(values, eagerOptions());
    ASSERT_EQ(values.size(), featureKeys.size());
    // The second sighting compiles the factory, so every object from then on lists its keys in sorted order.
    for (size_t i = 1; i < featureKeys.size(); i++) {
        ASSERT_EQ(R"(["alpha","beta","kappa","mid","omega","zeta"])", featureKeys[i]);
    }
}

TEST_P(TypedMapLiteralFactoryFixture, differentKeySetsGetTheirOwnFactories) {
    auto schema = subjectClass(ValueSchema::map(ValueSchema::string(), ValueSchema::doublePrecision()));
    std::vector<std::vector<std::string>> keySets = {
        {"a", "b", "c"}, {"a", "b", "d"}, {"a", "b", "c", "d"}, {"c", "b", "a"}};
    std::vector<Value> values;
    for (int i = 0; i < 40; i++) {
        auto features = makeFeaturesWithCapacity(keySets[i % keySets.size()], size_t(4) << (i % 5), i);
        values.emplace_back(makeSubject(schema, "s" + std::to_string(i), features));
    }

    auto stats = expectTypedMapsMatchFlagOff(values, eagerOptions(), KeyOrder::Sorted);
    ASSERT_FALSE(stats.disabled);
    // {"c", "b", "a"} is the same set as {"a", "b", "c"}.
    ASSERT_EQ(3u, stats.compiles);
    ASSERT_EQ(40u - 6u, stats.hits);
}

TEST_P(TypedMapLiteralFactoryFixture, signatureCollisionsAndSetMismatchesFallBackCorrectly) {
    auto schema = subjectClass(ValueSchema::map(ValueSchema::string(), ValueSchema::doublePrecision()));
    std::vector<std::string> first = {"p", "q", "r", "s"};
    std::vector<std::string> second = {"p", "q", "r", "t"};
    // Runs of three let each shape compile at signature 0 and then get displaced by the next one.
    std::vector<Value> values;
    for (int run = 0; run < 10; run++) {
        const auto& keys = run % 2 == 0 ? first : second;
        for (int i = 0; i < 3; i++) {
            auto seed = run * 3 + i;
            if (run % 5 == 4) {
                auto untyped = makeShared<ValueMap>();
                for (size_t j = 0; j < keys.size(); j++) {
                    (*untyped)[StringBox::fromString(keys[j])] = Value(seed * 10.0 + j);
                }
                values.emplace_back(Value(untyped));
            } else {
                auto features = makeFeaturesWithCapacity(keys, size_t(4) << (seed % 4), seed);
                values.emplace_back(makeSubject(schema, "s" + std::to_string(seed), features));
            }
        }
    }

    auto options = eagerOptions();
    options.collideSignaturesForTesting = true;
    auto stats = expectTypedMapsMatchFlagOff(values, options, KeyOrder::Sorted);
    ASSERT_FALSE(stats.disabled);
    ASSERT_GE(stats.compiles, 2u);
    ASSERT_LT(stats.hits, stats.lookups);
}

TEST_P(TypedMapLiteralFactoryFixture, factoryCallThatThrowsFallsBackForReorderedFeatureMaps) {
    auto schema = subjectClass(ValueSchema::map(ValueSchema::string(), ValueSchema::doublePrecision()));
    std::vector<std::string> keys = {"zeta", "alpha", "mid", "beta", "omega", "kappa"};
    std::vector<Value> values;
    for (int i = 0; i < 12; i++) {
        values.emplace_back(
            makeSubject(schema, "s" + std::to_string(i), makeFeaturesWithCapacity(keys, size_t(8) << (i % 6), i)));
    }

    auto options = eagerOptions();
    options.transformSourceForTesting = [](const std::string& /*source*/) {
        return std::string("(function(){ throw new Error('boom'); })");
    };
    auto stats = expectTypedMapsMatchFlagOff(values, options, KeyOrder::Sorted);
    ASSERT_FALSE(stats.disabled);
    ASSERT_EQ(1u, stats.compiles);
    ASSERT_GE(stats.hits, 1u);
}

TEST_P(TypedMapLiteralFactoryFixture, evictionBetweenLookupAndFactoryCallFallsBackForFeatureMaps) {
    auto schema = subjectClass(ValueSchema::map(ValueSchema::string(), ValueSchema::untyped()));
    std::vector<std::string> keys = {"zeta", "alpha", "mid", "beta", "omega"};
    std::vector<Value> values;
    for (int i = 0; i < 12; i++) {
        auto features = makeShared<ValueMap>();
        features->reserve(size_t(8) << (i % 5));
        for (size_t j = 0; j < keys.size(); j++) {
            auto nested = makeShared<ValueMap>();
            (*nested)[STRING_LITERAL("inner_a")] = Value(i * 1.0);
            (*nested)[STRING_LITERAL("inner_b")] = Value(j * 1.0);
            (*features)[StringBox::fromString(keys[j])] = Value(nested);
        }
        values.emplace_back(makeSubject(schema, "s" + std::to_string(i), features));
    }

    auto options = eagerOptions();
    options.capacity = 1;
    auto stats = expectTypedMapsMatchFlagOff(values, options, KeyOrder::Sorted);
    ASSERT_FALSE(stats.disabled);
    ASSERT_GT(stats.evictions, 0u);
}

class LiteralFactoryTweakProvider : public SharedPtrRefCountable, public ITweakValueProvider {
public:
    FlatMap<StringBox, int32_t> ints;

    StringBox getString(const StringBox& /*key*/, const StringBox& fallback) override {
        return fallback;
    }

    bool getBool(const StringBox& /*key*/, bool fallback) override {
        return fallback;
    }

    float getFloat(const StringBox& /*key*/, float fallback) override {
        return fallback;
    }

    int32_t getInt(const StringBox& key, int32_t fallback) override {
        const auto& it = ints.find(key);
        return it == ints.end() ? fallback : it->second;
    }

    Value getBinary(const StringBox& /*key*/, const Value& fallback) override {
        return fallback;
    }
};

class LiteralFactoryTweaksFixture : public TypedMapLiteralFactoryFixture {
protected:
    static JavaScriptLiteralFactoryCache::Options optionsFromTweaks(
        std::initializer_list<std::pair<const char*, int32_t>> values) {
        auto provider = makeShared<LiteralFactoryTweakProvider>();
        for (const auto& [key, value] : values) {
            provider->ints[StringBox::fromCString(key)] = value;
        }
        auto tweaks = makeShared<ValdiRuntimeTweaks>(provider.toShared());
        return tweaks->literalFactoryOptions();
    }

    static Value untypedMap(const std::vector<std::string>& keys, double seed) {
        auto map = makeShared<ValueMap>();
        for (size_t i = 0; i < keys.size(); i++) {
            (*map)[StringBox::fromString(keys[i])] = Value(seed + i);
        }
        return Value(map);
    }

    static Value smallObject(const Ref<ClassSchema>& schema, double seed) {
        return Value(ValueTypedObject::make(schema, {Value(seed), Value(seed + 1)}));
    }

    static Value fiveFieldObject(const Ref<ClassSchema>& schema, double seed) {
        return Value(ValueTypedObject::make(schema, {Value(seed), Value(seed), Value(seed), Value(seed), Value(seed)}));
    }

    static Ref<ClassSchema> fiveFieldClass() {
        std::vector<ClassPropertySchema> properties;
        for (size_t i = 0; i < 5; i++) {
            properties.emplace_back(StringBox::fromString("f" + std::to_string(i)), ValueSchema::doublePrecision());
        }
        return ValueSchema::cls(STRING_LITERAL("FiveFields"), false, properties.data(), properties.size())
            .getClassRef();
    }
};

TEST_P(LiteralFactoryTweaksFixture, noKeysKeepDefaultBehavior) {
    std::vector<Value> values;
    for (int i = 0; i < 10; i++) {
        values.emplace_back(untypedMap(numberedKeys("k", 5), i));
    }
    auto withTweaks = expectTypedMapsMatchFlagOff(values, optionsFromTweaks({}));
    auto withDefaults = expectTypedMapsMatchFlagOff(values, JavaScriptLiteralFactoryCache::Options());
    ASSERT_EQ(withDefaults.lookups, withTweaks.lookups);
    ASSERT_EQ(withDefaults.hits, withTweaks.hits);
    ASSERT_EQ(withDefaults.compiles, withTweaks.compiles);
    ASSERT_EQ(1u, withTweaks.compiles);
    ASSERT_EQ(6u, withTweaks.hits);
}

TEST_P(LiteralFactoryTweaksFixture, minKeysLetsSingleKeyMapsCompile) {
    std::vector<Value> values;
    for (int i = 0; i < 10; i++) {
        values.emplace_back(untypedMap({"only"}, i));
    }
    ASSERT_EQ(0u, expectTypedMapsMatchFlagOff(values, optionsFromTweaks({})).compiles);
    auto stats = expectTypedMapsMatchFlagOff(values, optionsFromTweaks({{"VALDI_LITERAL_FACTORY_MIN_KEYS", 1}}));
    ASSERT_EQ(1u, stats.compiles);
    ASSERT_EQ(6u, stats.hits);
}

TEST_P(LiteralFactoryTweaksFixture, invalidMinKeysFallsBackToDefault) {
    std::vector<Value> values;
    for (int i = 0; i < 10; i++) {
        values.emplace_back(untypedMap({"only"}, i));
    }
    for (int32_t invalid : {0, -1, 65}) {
        auto options = optionsFromTweaks({{"VALDI_LITERAL_FACTORY_MIN_KEYS", invalid}});
        ASSERT_EQ(3u, options.untypedMapMinKeys);
        ASSERT_EQ(0u, expectTypedMapsMatchFlagOff(values, options).compiles);
    }
}

TEST_P(LiteralFactoryTweaksFixture, typedMapFieldMinKeysIsIndependentOfUntypedMinimum) {
    auto schema = subjectClass(ValueSchema::map(ValueSchema::string(), ValueSchema::doublePrecision()));
    std::vector<Value> values;
    for (int i = 0; i < 10; i++) {
        auto features = makeShared<ValueMap>();
        (*features)[STRING_LITERAL("score")] = Value(1.0 * i);
        values.emplace_back(makeSubject(schema, "s" + std::to_string(i), features));
    }
    auto defaults = expectTypedMapsMatchFlagOff(values, optionsFromTweaks({}));
    ASSERT_EQ(1u, defaults.compiles);
    ASSERT_EQ(6u, defaults.hits);
    ASSERT_EQ(0u, defaults.objectFactoryCompiles);
    ASSERT_EQ(1u,
              expectTypedMapsMatchFlagOff(values, optionsFromTweaks({{"VALDI_LITERAL_FACTORY_MIN_KEYS", 5}})).compiles);
    auto stats = expectTypedMapsMatchFlagOff(
        values, optionsFromTweaks({{"VALDI_LITERAL_FACTORY_TYPED_MAP_FIELD_MIN_KEYS", 3}}));
    ASSERT_EQ(0u, stats.lookups);
    ASSERT_EQ(0u, stats.compiles);
}

TEST_P(LiteralFactoryTweaksFixture, typedObjectMinKeysLetsSmallClassesCompile) {
    auto schema = makeClass("Pair",
                            {ClassPropertySchema(STRING_LITERAL("a"), ValueSchema::doublePrecision()),
                             ClassPropertySchema(STRING_LITERAL("b"), ValueSchema::doublePrecision())});
    std::vector<Value> values;
    for (int i = 0; i < 10; i++) {
        values.emplace_back(smallObject(schema, i));
    }
    ASSERT_EQ(0u, expectTypedMapsMatchFlagOff(values, optionsFromTweaks({})).objectFactoryCompiles);
    auto stats = expectTypedMapsMatchFlagOff(
        values, optionsFromTweaks({{"VALDI_LITERAL_FACTORY_TYPED_OBJECT_MIN_KEYS", 2}}));
    ASSERT_EQ(1u, stats.objectFactoryCompiles);
}

TEST_P(LiteralFactoryTweaksFixture, maxObjectPropertiesBlocksWiderClasses) {
    auto schema = fiveFieldClass();
    std::vector<Value> values;
    for (int i = 0; i < 10; i++) {
        values.emplace_back(fiveFieldObject(schema, i));
    }
    ASSERT_EQ(1u, expectTypedMapsMatchFlagOff(values, optionsFromTweaks({})).objectFactoryCompiles);
    auto stats = expectTypedMapsMatchFlagOff(
        values,
        optionsFromTweaks(
            {{"VALDI_LITERAL_FACTORY_TYPED_OBJECT_MIN_KEYS", 1}, {"VALDI_LITERAL_FACTORY_MAX_OBJECT_PROPERTIES", 3}}));
    ASSERT_EQ(0u, stats.objectFactoryCompiles);
}

TEST_P(LiteralFactoryTweaksFixture, capacityEvictsLeastRecentlyUsedShape) {
    std::vector<Value> values;
    for (const char* prefix : {"a", "b", "c"}) {
        for (int i = 0; i < 5; i++) {
            values.emplace_back(untypedMap(numberedKeys(prefix, 5), i));
        }
    }
    auto defaults = expectTypedMapsMatchFlagOff(values, optionsFromTweaks({}));
    ASSERT_EQ(3u, defaults.compiles);
    ASSERT_EQ(0u, defaults.evictions);
    ASSERT_EQ(3u, defaults.size);
    auto stats = expectTypedMapsMatchFlagOff(values, optionsFromTweaks({{"VALDI_LITERAL_FACTORY_CAPACITY", 2}}));
    ASSERT_EQ(3u, stats.compiles);
    ASSERT_EQ(1u, stats.evictions);
    ASSERT_EQ(2u, stats.size);
}

TEST_P(LiteralFactoryTweaksFixture, maxKeysRejectsWiderMaps) {
    std::vector<Value> values;
    for (int i = 0; i < 10; i++) {
        values.emplace_back(untypedMap(numberedKeys("k", 5), i));
    }
    ASSERT_EQ(1u, expectTypedMapsMatchFlagOff(values, optionsFromTweaks({})).compiles);
    auto stats = expectTypedMapsMatchFlagOff(
        values, optionsFromTweaks({{"VALDI_LITERAL_FACTORY_MIN_KEYS", 1}, {"VALDI_LITERAL_FACTORY_MAX_KEYS", 4}}));
    ASSERT_EQ(0u, stats.lookups);
    ASSERT_EQ(0u, stats.compiles);
}

TEST_P(LiteralFactoryTweaksFixture, maxKeysIsClampedToTheStackArraySize) {
    ASSERT_EQ(JavaScriptLiteralFactoryCache::kMaxMapKeys,
              optionsFromTweaks({{"VALDI_LITERAL_FACTORY_MAX_KEYS", 1000}}).maxKeys);

    auto options = eagerOptions();
    options.maxKeys = 1000;
    options.maxObjectProperties = 100000;
    auto wrapper = createWrapper(true);
    installCache(wrapper, options);
    wrapper.withContext([&](IJavaScriptContext& context, JSExceptionTracker& /*exceptionTracker*/) {
        const auto& clamped = context.getLiteralFactoryCache()->getOptions();
        ASSERT_EQ(JavaScriptLiteralFactoryCache::kMaxMapKeys, clamped.maxKeys);
        ASSERT_EQ(JavaScriptLiteralFactoryCache::kMaxObjectProperties, clamped.maxObjectProperties);
    });

    std::vector<Value> values;
    for (int i = 0; i < 4; i++) {
        values.emplace_back(untypedMap(numberedKeys("w", JavaScriptLiteralFactoryCache::kMaxMapKeys + 1), i));
        values.emplace_back(untypedMap(numberedKeys("n", JavaScriptLiteralFactoryCache::kMaxMapKeys), i));
    }
    auto actual = describeAll(wrapper, values);
    ASSERT_EQ(describeWithoutFactory(values), actual);
    auto stats = getStats(wrapper);
    ASSERT_EQ(4u, stats.lookups);
    ASSERT_EQ(1u, stats.compiles);
}

TEST_P(LiteralFactoryTweaksFixture, candidateCapacityLimitsTrackedShapes) {
    std::vector<Value> values;
    for (int i = 0; i < 20; i++) {
        values.emplace_back(untypedMap(numberedKeys(i % 2 == 0 ? "a" : "b", 5), i));
    }
    ASSERT_EQ(2u, expectTypedMapsMatchFlagOff(values, optionsFromTweaks({})).compiles);
    auto stats =
        expectTypedMapsMatchFlagOff(values, optionsFromTweaks({{"VALDI_LITERAL_FACTORY_CANDIDATE_CAPACITY", 1}}));
    ASSERT_EQ(0u, stats.compiles);
}

TEST_P(LiteralFactoryTweaksFixture, promoteAfterChangesTheCompileThreshold) {
    std::vector<Value> values;
    for (int i = 0; i < 2; i++) {
        values.emplace_back(untypedMap(numberedKeys("k", 5), i));
    }
    ASSERT_EQ(0u, expectTypedMapsMatchFlagOff(values, optionsFromTweaks({})).compiles);
    ASSERT_EQ(1u,
              expectTypedMapsMatchFlagOff(values, optionsFromTweaks({{"VALDI_LITERAL_FACTORY_PROMOTE_AFTER", 2}}))
                  .compiles);
}

TEST_P(LiteralFactoryTweaksFixture, bypassKeysControlAdaptiveBypass) {
    std::vector<Value> values;
    for (int i = 0; i < 80; i++) {
        values.emplace_back(untypedMap(numberedKeys("u" + std::to_string(i) + "_", 5), i));
    }
    ASSERT_EQ(0u, expectTypedMapsMatchFlagOff(values, optionsFromTweaks({})).bypassedWindows);
    ASSERT_EQ(
        2u,
        expectTypedMapsMatchFlagOff(values, optionsFromTweaks({{"VALDI_LITERAL_FACTORY_WINDOW_SIZE", 8}})).bypassedWindows);
    ASSERT_EQ(5u,
              expectTypedMapsMatchFlagOff(
                  values,
                  optionsFromTweaks({{"VALDI_LITERAL_FACTORY_WINDOW_SIZE", 8}, {"VALDI_LITERAL_FACTORY_BYPASS_WINDOWS", 1}}))
                  .bypassedWindows);
    ASSERT_EQ(0u,
              expectTypedMapsMatchFlagOff(values,
                                          optionsFromTweaks({{"VALDI_LITERAL_FACTORY_WINDOW_SIZE", 8},
                                                             {"VALDI_LITERAL_FACTORY_BYPASS_MISS_PERCENT", 100}}))
                  .bypassedWindows);
}

INSTANTIATE_TEST_SUITE_P(LiteralFactoryTweaksTests,
                         LiteralFactoryTweaksFixture,
                         ::testing::Values(JavaScriptEngineTestCase::QuickJS,
                                           JavaScriptEngineTestCase::JSCore,
                                           JavaScriptEngineTestCase::Hermes),
                         PrintJavaScriptEngineType());

INSTANTIATE_TEST_SUITE_P(TypedMapLiteralFactoryTests,
                         TypedMapLiteralFactoryFixture,
                         ::testing::Values(JavaScriptEngineTestCase::QuickJS,
                                           JavaScriptEngineTestCase::JSCore,
                                           JavaScriptEngineTestCase::Hermes),
                         PrintJavaScriptEngineType());

INSTANTIATE_TEST_SUITE_P(ObjectLiteralFactoryTests,
                         ObjectLiteralFactoryFixture,
                         ::testing::Values(JavaScriptEngineTestCase::QuickJS,
                                           JavaScriptEngineTestCase::JSCore,
                                           JavaScriptEngineTestCase::Hermes),
                         PrintJavaScriptEngineType());

} // namespace

} // namespace ValdiTest
