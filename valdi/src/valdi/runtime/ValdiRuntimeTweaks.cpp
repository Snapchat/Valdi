//
//  ValdiRuntimeTweaks.cpp
//  valdi
//
//  Created by Simon Corsin on 3/1/22.
//

#include "valdi/runtime/ValdiRuntimeTweaks.hpp"
#include "valdi/valdi.pb.h"
#include "valdi_core/cpp/Utils/Bytes.hpp"
#include "valdi_core/cpp/Utils/ConsoleLogger.hpp"
#include "valdi_core/cpp/Utils/Format.hpp"
#include "valdi_core/cpp/Utils/JSONReader.hpp"
#include "valdi_core/cpp/Utils/StringBox.hpp"
#include "valdi_core/cpp/Utils/StringCache.hpp"
#include "valdi_core/cpp/Utils/ValueTypedArray.hpp"
#include "valdi_core/cpp/Utils/ValueUtils.hpp"

namespace Valdi {

bool ValdiRuntimeTweaks::getConfigKey(const char* key) const {
    auto configKey = StringCache::getGlobal().makeStringFromLiteral(std::string_view(key));
    return _tweakValueProvider->getBool(configKey, false);
}

int32_t ValdiRuntimeTweaks::getPositiveIntConfigKey(const char* key, int32_t fallback) const {
    auto configKey = StringCache::getGlobal().makeStringFromLiteral(std::string_view(key));
    auto value = _tweakValueProvider->getInt(configKey, fallback);
    return value > 0 ? value : fallback;
}

size_t ValdiRuntimeTweaks::getBoundedSizeConfigKey(const char* key, size_t fallback, size_t min, size_t max) const {
    auto configKey = StringCache::getGlobal().makeStringFromLiteral(std::string_view(key));
    auto value = _tweakValueProvider->getInt(configKey, static_cast<int32_t>(fallback));
    if (value < 0 || static_cast<size_t>(value) < min || static_cast<size_t>(value) > max) {
        return fallback;
    }
    return static_cast<size_t>(value);
}

ValdiRuntimeTweaks::ValdiRuntimeTweaks(const Shared<ITweakValueProvider>& tweakValueProvider)
    : _tweakValueProvider(tweakValueProvider) {}
ValdiRuntimeTweaks::~ValdiRuntimeTweaks() = default;

bool ValdiRuntimeTweaks::enableAccessibility() const {
    return getConfigKey("VALDI_ENABLE_ACCESSIBILITY_TRAITS");
}

bool ValdiRuntimeTweaks::enableTeardownIdleWorkerEvictionIos() const {
    return getConfigKey("VALDI_ENABLE_TEARDOWN_IDLE_WORKER_EVICTION_IOS");
}

bool ValdiRuntimeTweaks::enableDeferredGC() const {
    return getConfigKey("VALDI_ENABLE_DEFERRED_GC");
}

bool ValdiRuntimeTweaks::enableCommonJsModuleLoader() const {
    return getConfigKey("VALDI_ENABLE_COMMONJS_MODULE_LOADER");
}

bool ValdiRuntimeTweaks::enableModuleUnloadWorklist() const {
    return getConfigKey("VALDI_ENABLE_MODULE_UNLOAD_WORKLIST_ANDROID");
}

bool ValdiRuntimeTweaks::skipTrailingUnloadGc() const {
    return getConfigKey("VALDI_SKIP_TRAILING_UNLOAD_GC_ANDROID");
}

bool ValdiRuntimeTweaks::disableHotReloaderLazyDenylist() const {
    return getConfigKey("VALDI_DISABLE_HOTRELOADER_LAZY_DENYLIST");
}

bool ValdiRuntimeTweaks::disableSyncCallsInCallingThread() const {
    return getConfigKey("VALDI_DISABLE_SYNC_CALLS_IN_CALLING_THREAD");
}

bool ValdiRuntimeTweaks::enableTSN() const {
    return getConfigKey("VALDI_ENABLE_TSN");
}

bool ValdiRuntimeTweaks::shouldNudgeJSThread() const {
    return getConfigKey("VALDI_ENABLE_JSTHREAD_NUDGE");
}

bool ValdiRuntimeTweaks::enableTSNForModule(const StringBox& moduleName) const {
    auto const key = StringCache::getGlobal().makeStringFromLiteral(std::string_view("VALDI_TSN_ENABLED_MODULES"));
    auto const fallback = Value(makeShared<ValueTypedArray>(TypedArrayType::Uint8Array, Valdi::BytesView()));

    Value binary = _tweakValueProvider->getBinary(key, fallback);

    // If configured (has at least one per-module config, use per-module config)
    if (binary.isTypedArray()) {
        const ValueTypedArray* array = binary.getTypedArray();
        const BytesView& bytes = array->getBuffer();

        Valdi::TsnConfig tsnConfig;
        bool parsed = tsnConfig.ParseFromArray(bytes.data(), static_cast<int>(bytes.size()));

        if (parsed) {
            // trivial first pass because this is only used for a very small number of elements
            for (const auto& module : tsnConfig.enabled_modules()) {
                if (moduleName.hasPrefix(module.c_str())) {
                    Valdi::ConsoleLogger::getLogger().log(
                        Valdi::LogTypeDebug, fmt::format("TSN enabled for module: {} ", moduleName.slowToString()));
                    return true; // prefix match success
                }
            }
            // has configured modules, but not a match, return false
            // not configured (empty list), return true
            return tsnConfig.enabled_modules_size() == 0;
        }
    }
    // If not configured(null, failing to parse), return true
    // (fallback to global tsn config)
    return true;
}

bool ValdiRuntimeTweaks::disableAnimationRemoveOnCompleteIos() const {
    return getConfigKey("VALDI_DISABLE_ANIMATION_REMOVE_ON_COMPLETE_IOS");
}

bool ValdiRuntimeTweaks::skipStaleAnimationsOnRecycledViewsIos() const {
    return getConfigKey("VALDI_SKIP_STALE_ANIMATIONS_ON_RECYCLED_VIEWS_IOS");
}

bool ValdiRuntimeTweaks::enableScopedContextStackTraceCapture() const {
    static const StringBox kKey =
        StringCache::getGlobal().makeStringFromLiteral("VALDI_ENABLE_SCOPED_CONTEXT_STACK_TRACE_CAPTURE");
    return _tweakValueProvider->getBool(kKey, false);
}

bool ValdiRuntimeTweaks::enableRenderRequestContextFix() const {
    auto configKey =
        StringCache::getGlobal().makeStringFromLiteral(std::string_view("VALDI_ENABLE_RENDER_REQUEST_CONTEXT_FIX"));
    return _tweakValueProvider->getBool(configKey, true);
}

bool ValdiRuntimeTweaks::enableResolutionTeardownDegrade() const {
    auto configKey =
        StringCache::getGlobal().makeStringFromLiteral(std::string_view("VALDI_ENABLE_RESOLUTION_TEARDOWN_DEGRADE"));
    return _tweakValueProvider->getBool(configKey, true);
}

bool ValdiRuntimeTweaks::useCooperativeTermination() const {
    auto configKey =
        StringCache::getGlobal().makeStringFromLiteral(std::string_view("VALDI_USE_COOPERATIVE_TERMINATION"));
    return _tweakValueProvider->getBool(configKey, true);
}

bool ValdiRuntimeTweaks::joinJsThreadOnTeardown() const {
    auto configKey =
        StringCache::getGlobal().makeStringFromLiteral(std::string_view("VALDI_JOIN_JS_THREAD_ON_TEARDOWN"));
    return _tweakValueProvider->getBool(configKey, true);
}

bool ValdiRuntimeTweaks::refuseDispatchAfterJsQueueTeardown() const {
    auto configKey = StringCache::getGlobal().makeStringFromLiteral(
        std::string_view("VALDI_REFUSE_DISPATCH_AFTER_JS_QUEUE_TEARDOWN"));
    return _tweakValueProvider->getBool(configKey, true);
}

bool ValdiRuntimeTweaks::enableTeardownStopOrphanedWorkers() const {
    auto configKey =
        StringCache::getGlobal().makeStringFromLiteral(std::string_view("VALDI_ENABLE_TEARDOWN_STOP_ORPHANED_WORKERS"));
    return _tweakValueProvider->getBool(configKey, false);
}

bool ValdiRuntimeTweaks::applyManagedChildFramePadding() const {
    auto configKey =
        StringCache::getGlobal().makeStringFromLiteral(std::string_view("VALDI_MANAGES_CHILD_FRAME_PADDING_ENABLED"));
    return _tweakValueProvider->getBool(configKey, true);
}

bool ValdiRuntimeTweaks::disableHitTestSyncDeadline() const {
    return getConfigKey("VALDI_DISABLE_HIT_TEST_SYNC_DEADLINE");
}

bool ValdiRuntimeTweaks::disableSyncDeadlineCircuitBreaker() const {
    return getConfigKey("VALDI_DISABLE_SYNC_DEADLINE_CIRCUIT_BREAKER");
}

bool ValdiRuntimeTweaks::enableProtobufSafeFieldSet() const {
    auto configKey = StringCache::getGlobal().makeStringFromLiteral(
        std::string_view("VALDI_ENABLE_FRAMEWORK_PROTOBUF_SAFE_FIELD_SET"));
    return _tweakValueProvider->getBool(configKey, true);
}

bool ValdiRuntimeTweaks::useTopDownMoveOrder() const {
    auto configKey =
        StringCache::getGlobal().makeStringFromLiteral(std::string_view("VALDI_MAX_VIEW_OPERATIONS_PROCESSING_TIME"));
    return _tweakValueProvider->getInt(configKey, 0) > 0;
}

bool ValdiRuntimeTweaks::enableMmapModuleArchiveCacheReuse() const {
    return getConfigKey("VALDI_MMAP_MODULE_ARCHIVES_CACHE_REUSE");
}

bool ValdiRuntimeTweaks::enableModuleArchiveBytecodeCompile() const {
    return getConfigKey("VALDI_ENABLE_MODULE_ARCHIVE_BYTECODE_COMPILE");
}

bool ValdiRuntimeTweaks::skipSourceMapLookup() const {
    return getConfigKey("VALDI_SKIP_SOURCE_MAP_LOOKUP");
}

bool ValdiRuntimeTweaks::disableViewPoolingOnLayoutCallbacks() const {
    return getConfigKey("VALDI_DISABLE_VIEW_POOLING_ON_LAYOUT_CALLBACKS");
}

bool ValdiRuntimeTweaks::enableANRFrameDurations() const {
    return getConfigKey("VALDI_ENABLE_ANR_FRAME_DURATIONS");
}

bool ValdiRuntimeTweaks::enableANRSampling() const {
    return getConfigKey("VALDI_ENABLE_ANR_SAMPLING");
}

int32_t ValdiRuntimeTweaks::anrSamplingIntervalMs() const {
    return getPositiveIntConfigKey("VALDI_ANR_SAMPLING_INTERVAL_MS", 50);
}

int32_t ValdiRuntimeTweaks::anrSamplingMaxSamples() const {
    return getPositiveIntConfigKey("VALDI_ANR_SAMPLING_MAX_SAMPLES", 128);
}

bool ValdiRuntimeTweaks::enableFixFlexBasisFitContent() const {
    return getConfigKey("VALDI_ENABLE_FIX_FLEX_BASIS_FIT_CONTENT");
}

bool ValdiRuntimeTweaks::enableIosNativeDateFormatting() const {
    return getConfigKey("VALDI_ENABLE_IOS_NATIVE_DATE_FORMATTING");
}

bool ValdiRuntimeTweaks::enableLiteralFactory() const {
    return getConfigKey("VALDI_LITERAL_FACTORY_ENABLED");
}

JavaScriptLiteralFactoryCache::Options ValdiRuntimeTweaks::literalFactoryOptions() const {
    using Cache = JavaScriptLiteralFactoryCache;
    Cache::Options options;
    options.untypedMapMinKeys =
        getBoundedSizeConfigKey("VALDI_LITERAL_FACTORY_MIN_KEYS", options.untypedMapMinKeys, 1, Cache::kMaxMapKeys);
    options.typedMapFieldMinKeys = getBoundedSizeConfigKey(
        "VALDI_LITERAL_FACTORY_TYPED_MAP_FIELD_MIN_KEYS", options.typedMapFieldMinKeys, 1, Cache::kMaxMapKeys);
    options.typedObjectMinKeys = getBoundedSizeConfigKey(
        "VALDI_LITERAL_FACTORY_TYPED_OBJECT_MIN_KEYS", options.typedObjectMinKeys, 1, Cache::kMaxObjectProperties);
    options.maxKeys = getBoundedSizeConfigKey("VALDI_LITERAL_FACTORY_MAX_KEYS", options.maxKeys, 1, Cache::kMaxMapKeys);
    options.maxObjectProperties = getBoundedSizeConfigKey(
        "VALDI_LITERAL_FACTORY_MAX_OBJECT_PROPERTIES", options.maxObjectProperties, 1, Cache::kMaxObjectProperties);
    options.maxObjectFactories =
        getBoundedSizeConfigKey("VALDI_LITERAL_FACTORY_MAX_OBJECT_FACTORIES", options.maxObjectFactories, 1, 4096);
    options.capacity = getBoundedSizeConfigKey("VALDI_LITERAL_FACTORY_CAPACITY", options.capacity, 1, 4096);
    options.promoteAfter = getBoundedSizeConfigKey("VALDI_LITERAL_FACTORY_PROMOTE_AFTER", options.promoteAfter, 1, 1000);
    options.candidateCapacity =
        getBoundedSizeConfigKey("VALDI_LITERAL_FACTORY_CANDIDATE_CAPACITY", options.candidateCapacity, 1, 65536);
    options.windowSize = getBoundedSizeConfigKey("VALDI_LITERAL_FACTORY_WINDOW_SIZE", options.windowSize, 1, 1 << 20);
    options.bypassMissPercent =
        getBoundedSizeConfigKey("VALDI_LITERAL_FACTORY_BYPASS_MISS_PERCENT", options.bypassMissPercent, 1, 100);
    options.bypassWindows =
        getBoundedSizeConfigKey("VALDI_LITERAL_FACTORY_BYPASS_WINDOWS", options.bypassWindows, 1, 1000);
    return options;
}

int32_t ValdiRuntimeTweaks::preloadYieldChunkSize() const {
    auto configKey = StringCache::getGlobal().makeStringFromLiteral(std::string_view("VALDI_PRELOAD_YIELD_CHUNK_SIZE"));
    return _tweakValueProvider->getInt(configKey, 0);
}

} // namespace Valdi
