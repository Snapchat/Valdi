#include <gtest/gtest.h>

#include "valdi/runtime/Context/ViewNodeTree.hpp"
#include "valdi/runtime/ValdiRuntimeTweaks.hpp"
#include "valdi/valdi.pb.h"
#include "valdi_core/cpp/Utils/Bytes.hpp"
#include "valdi_core/cpp/Utils/StringCache.hpp"
#include "valdi_core/cpp/Utils/ValueMap.hpp"
#include "valdi_core/cpp/Utils/ValueTypedArray.hpp"

using namespace Valdi;

namespace ValdiTest {

namespace {
class TestTweakValueProvider : public SharedPtrRefCountable, public ITweakValueProvider {
public:
    Value config;

    StringBox getString(const StringBox& key, const StringBox& fallback) override {
        return config.getMapValue(key).toStringBox();
    }

    bool getBool(const StringBox& key, bool fallback) override {
        return config.getMapValue(key).toBool();
    }

    float getFloat(const StringBox& key, float fallback) override {
        return config.getMapValue(key).toFloat();
    }

    int32_t getInt(const StringBox& key, int32_t fallback) override {
        return config.getMapValue(key).toInt();
    }

    Value getBinary(const StringBox& key, const Value& fallback) override {
        return config.getMapValue(key);
    }
};
} // namespace

TEST(RuntimeTweaks, tsnPerModuleSetting) {
    auto provider = makeShared<TestTweakValueProvider>();
    auto tweaks = makeShared<ValdiRuntimeTweaks>(provider.toShared());

    // not configured - always true
    ASSERT_TRUE(tweaks->enableTSNForModule(STRING_LITERAL("valdi_core")));
    ASSERT_TRUE(tweaks->enableTSNForModule(STRING_LITERAL("add_friends")));

    // create config for valdi_core
    Valdi::TsnConfig tsnConfig;
    tsnConfig.add_enabled_modules("valdi_core");

    auto len = tsnConfig.ByteSizeLong();
    std::vector<uint8_t> buffer(len);
    bool success = tsnConfig.SerializeToArray(buffer.data(), static_cast<int>(buffer.size()));
    ASSERT_TRUE(success);

    auto bytes = makeShared<Bytes>();
    bytes->assignVec(std::move(buffer));
    auto arrayValue = Value(makeShared<ValueTypedArray>(TypedArrayType::Uint8Array, Valdi::BytesView(bytes)));

    auto config = makeShared<ValueMap>();
    (*config)[STRING_LITERAL("VALDI_TSN_ENABLED_MODULES")] = arrayValue;

    // test only valdi_core is enabled
    provider->config = Value(config);
    ASSERT_TRUE(tweaks->enableTSNForModule(STRING_LITERAL("valdi_core")));
    ASSERT_FALSE(tweaks->enableTSNForModule(STRING_LITERAL("add_friends")));
}

TEST(RuntimeTweaks, disableViewPoolingOnLayoutCallbacksIsOffByDefault) {
    auto provider = makeShared<TestTweakValueProvider>();
    auto tweaks = makeShared<ValdiRuntimeTweaks>(provider.toShared());

    ASSERT_FALSE(tweaks->disableViewPoolingOnLayoutCallbacks());

    auto config = makeShared<ValueMap>();
    (*config)[STRING_LITERAL("VALDI_DISABLE_VIEW_POOLING_ON_LAYOUT_CALLBACKS")] = Value(true);
    provider->config = Value(config);
    ASSERT_TRUE(tweaks->disableViewPoolingOnLayoutCallbacks());
}

TEST(RuntimeTweaks, skipStaleAnimationsOnRecycledViewsIosIsOffByDefault) {
    auto provider = makeShared<TestTweakValueProvider>();
    auto tweaks = makeShared<ValdiRuntimeTweaks>(provider.toShared());

    ASSERT_FALSE(tweaks->skipStaleAnimationsOnRecycledViewsIos());

    auto config = makeShared<ValueMap>();
    (*config)[STRING_LITERAL("VALDI_SKIP_STALE_ANIMATIONS_ON_RECYCLED_VIEWS_IOS")] = Value(true);
    provider->config = Value(config);
    ASSERT_TRUE(tweaks->skipStaleAnimationsOnRecycledViewsIos());
}

TEST(RuntimeTweaks, literalFactoryIsOffByDefault) {
    auto provider = makeShared<TestTweakValueProvider>();
    auto tweaks = makeShared<ValdiRuntimeTweaks>(provider.toShared());

    ASSERT_FALSE(tweaks->enableLiteralFactory());

    auto config = makeShared<ValueMap>();
    (*config)[STRING_LITERAL("VALDI_LITERAL_FACTORY_ENABLED")] = Value(true);
    provider->config = Value(config);
    ASSERT_TRUE(tweaks->enableLiteralFactory());
}

void expectDefaultLiteralFactoryOptions(const JavaScriptLiteralFactoryCache::Options& options) {
    JavaScriptLiteralFactoryCache::Options defaults;
    ASSERT_EQ(defaults.untypedMapMinKeys, options.untypedMapMinKeys);
    ASSERT_EQ(defaults.typedMapFieldMinKeys, options.typedMapFieldMinKeys);
    ASSERT_EQ(defaults.typedObjectMinKeys, options.typedObjectMinKeys);
    ASSERT_EQ(defaults.maxKeys, options.maxKeys);
    ASSERT_EQ(defaults.maxObjectProperties, options.maxObjectProperties);
    ASSERT_EQ(defaults.maxObjectFactories, options.maxObjectFactories);
    ASSERT_EQ(defaults.capacity, options.capacity);
    ASSERT_EQ(defaults.promoteAfter, options.promoteAfter);
    ASSERT_EQ(defaults.candidateCapacity, options.candidateCapacity);
    ASSERT_EQ(defaults.windowSize, options.windowSize);
    ASSERT_EQ(defaults.bypassMissPercent, options.bypassMissPercent);
    ASSERT_EQ(defaults.bypassWindows, options.bypassWindows);
}

TEST(RuntimeTweaks, literalFactoryOptionsMatchDefaultsWithoutKeys) {
    auto provider = makeShared<TestTweakValueProvider>();
    auto tweaks = makeShared<ValdiRuntimeTweaks>(provider.toShared());
    expectDefaultLiteralFactoryOptions(tweaks->literalFactoryOptions());

    JavaScriptLiteralFactoryCache::Options defaults;
    ASSERT_EQ(3u, defaults.untypedMapMinKeys);
    ASSERT_EQ(1u, defaults.typedMapFieldMinKeys);
    ASSERT_EQ(5u, defaults.typedObjectMinKeys);
    ASSERT_EQ(64u, defaults.maxKeys);
    ASSERT_EQ(256u, defaults.maxObjectProperties);
    ASSERT_EQ(256u, defaults.maxObjectFactories);
    ASSERT_EQ(64u, defaults.capacity);
    ASSERT_EQ(4u, defaults.promoteAfter);
    ASSERT_EQ(256u, defaults.candidateCapacity);
    ASSERT_EQ(512u, defaults.windowSize);
    ASSERT_EQ(50u, defaults.bypassMissPercent);
    ASSERT_EQ(8u, defaults.bypassWindows);
}

TEST(RuntimeTweaks, literalFactoryOptionsReadEveryKey) {
    auto provider = makeShared<TestTweakValueProvider>();
    auto tweaks = makeShared<ValdiRuntimeTweaks>(provider.toShared());
    auto config = makeShared<ValueMap>();
    (*config)[STRING_LITERAL("VALDI_LITERAL_FACTORY_MIN_KEYS")] = Value(4);
    (*config)[STRING_LITERAL("VALDI_LITERAL_FACTORY_TYPED_MAP_FIELD_MIN_KEYS")] = Value(2);
    (*config)[STRING_LITERAL("VALDI_LITERAL_FACTORY_TYPED_OBJECT_MIN_KEYS")] = Value(7);
    (*config)[STRING_LITERAL("VALDI_LITERAL_FACTORY_MAX_KEYS")] = Value(32);
    (*config)[STRING_LITERAL("VALDI_LITERAL_FACTORY_MAX_OBJECT_PROPERTIES")] = Value(512);
    (*config)[STRING_LITERAL("VALDI_LITERAL_FACTORY_MAX_OBJECT_FACTORIES")] = Value(9);
    (*config)[STRING_LITERAL("VALDI_LITERAL_FACTORY_CAPACITY")] = Value(2);
    (*config)[STRING_LITERAL("VALDI_LITERAL_FACTORY_PROMOTE_AFTER")] = Value(2);
    (*config)[STRING_LITERAL("VALDI_LITERAL_FACTORY_CANDIDATE_CAPACITY")] = Value(16);
    (*config)[STRING_LITERAL("VALDI_LITERAL_FACTORY_WINDOW_SIZE")] = Value(128);
    (*config)[STRING_LITERAL("VALDI_LITERAL_FACTORY_BYPASS_MISS_PERCENT")] = Value(90);
    (*config)[STRING_LITERAL("VALDI_LITERAL_FACTORY_BYPASS_WINDOWS")] = Value(3);
    provider->config = Value(config);

    auto options = tweaks->literalFactoryOptions();
    ASSERT_EQ(4u, options.untypedMapMinKeys);
    ASSERT_EQ(2u, options.typedMapFieldMinKeys);
    ASSERT_EQ(7u, options.typedObjectMinKeys);
    ASSERT_EQ(32u, options.maxKeys);
    ASSERT_EQ(512u, options.maxObjectProperties);
    ASSERT_EQ(9u, options.maxObjectFactories);
    ASSERT_EQ(2u, options.capacity);
    ASSERT_EQ(2u, options.promoteAfter);
    ASSERT_EQ(16u, options.candidateCapacity);
    ASSERT_EQ(128u, options.windowSize);
    ASSERT_EQ(90u, options.bypassMissPercent);
    ASSERT_EQ(3u, options.bypassWindows);
}

TEST(RuntimeTweaks, literalFactoryOptionsRejectOutOfRangeValues) {
    auto provider = makeShared<TestTweakValueProvider>();
    auto tweaks = makeShared<ValdiRuntimeTweaks>(provider.toShared());
    for (int32_t invalid : {-1, 0}) {
        auto config = makeShared<ValueMap>();
        for (const char* key : {"VALDI_LITERAL_FACTORY_MIN_KEYS",
                                "VALDI_LITERAL_FACTORY_TYPED_MAP_FIELD_MIN_KEYS",
                                "VALDI_LITERAL_FACTORY_TYPED_OBJECT_MIN_KEYS",
                                "VALDI_LITERAL_FACTORY_MAX_KEYS",
                                "VALDI_LITERAL_FACTORY_MAX_OBJECT_PROPERTIES",
                                "VALDI_LITERAL_FACTORY_MAX_OBJECT_FACTORIES",
                                "VALDI_LITERAL_FACTORY_CAPACITY",
                                "VALDI_LITERAL_FACTORY_PROMOTE_AFTER",
                                "VALDI_LITERAL_FACTORY_CANDIDATE_CAPACITY",
                                "VALDI_LITERAL_FACTORY_WINDOW_SIZE",
                                "VALDI_LITERAL_FACTORY_BYPASS_MISS_PERCENT",
                                "VALDI_LITERAL_FACTORY_BYPASS_WINDOWS"}) {
            (*config)[StringBox::fromCString(key)] = Value(invalid);
        }
        provider->config = Value(config);
        expectDefaultLiteralFactoryOptions(tweaks->literalFactoryOptions());
    }

    auto config = makeShared<ValueMap>();
    (*config)[STRING_LITERAL("VALDI_LITERAL_FACTORY_MIN_KEYS")] = Value(65);
    (*config)[STRING_LITERAL("VALDI_LITERAL_FACTORY_TYPED_MAP_FIELD_MIN_KEYS")] = Value(65);
    (*config)[STRING_LITERAL("VALDI_LITERAL_FACTORY_TYPED_OBJECT_MIN_KEYS")] = Value(1025);
    (*config)[STRING_LITERAL("VALDI_LITERAL_FACTORY_MAX_KEYS")] = Value(65);
    (*config)[STRING_LITERAL("VALDI_LITERAL_FACTORY_MAX_OBJECT_PROPERTIES")] = Value(1025);
    (*config)[STRING_LITERAL("VALDI_LITERAL_FACTORY_MAX_OBJECT_FACTORIES")] = Value(4097);
    (*config)[STRING_LITERAL("VALDI_LITERAL_FACTORY_CAPACITY")] = Value(4097);
    (*config)[STRING_LITERAL("VALDI_LITERAL_FACTORY_PROMOTE_AFTER")] = Value(1001);
    (*config)[STRING_LITERAL("VALDI_LITERAL_FACTORY_CANDIDATE_CAPACITY")] = Value(65537);
    (*config)[STRING_LITERAL("VALDI_LITERAL_FACTORY_WINDOW_SIZE")] = Value((1 << 20) + 1);
    (*config)[STRING_LITERAL("VALDI_LITERAL_FACTORY_BYPASS_MISS_PERCENT")] = Value(101);
    (*config)[STRING_LITERAL("VALDI_LITERAL_FACTORY_BYPASS_WINDOWS")] = Value(1001);
    provider->config = Value(config);
    expectDefaultLiteralFactoryOptions(tweaks->literalFactoryOptions());
}

TEST(RuntimeTweaks, viewPoolingOnLayoutCallbacksKillswitchReachesViewNodeTree) {
    auto provider = makeShared<TestTweakValueProvider>();
    auto tweaks = makeShared<ValdiRuntimeTweaks>(provider.toShared());

    ASSERT_TRUE(ViewNodeTree::shouldKeepViewPoolingOnLayoutCallbacks(nullptr));
    ASSERT_TRUE(ViewNodeTree::shouldKeepViewPoolingOnLayoutCallbacks(tweaks.get()));

    auto config = makeShared<ValueMap>();
    (*config)[STRING_LITERAL("VALDI_DISABLE_VIEW_POOLING_ON_LAYOUT_CALLBACKS")] = Value(true);
    provider->config = Value(config);
    ASSERT_FALSE(ViewNodeTree::shouldKeepViewPoolingOnLayoutCallbacks(tweaks.get()));
}

} // namespace ValdiTest
