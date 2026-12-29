//
//  ValdiRuntimeTweaks.hpp
//  valdi
//
//  Created by Simon Corsin on 3/1/22.
//

#pragma once

#include "valdi/runtime/Interfaces/ITweakValueProvider.hpp"
#include "valdi/runtime/JavaScript/JavaScriptLiteralFactoryCache.hpp"
#include "valdi_core/cpp/Context/PlatformType.hpp"
#include "valdi_core/cpp/Utils/Shared.hpp"
#include "valdi_core/cpp/Utils/Value.hpp"

namespace Valdi {

class ValdiRuntimeTweaks : public SimpleRefCountable {
public:
    ValdiRuntimeTweaks(const Shared<ITweakValueProvider>& tweakValueProvider);
    ~ValdiRuntimeTweaks() override;

    bool enableAccessibility() const;
    bool enableDeferredGC() const;
    bool enableCommonJsModuleLoader() const;
    bool enableModuleUnloadWorklist() const;
    bool skipTrailingUnloadGc() const;
    bool disableHotReloaderLazyDenylist() const;
    bool disableSyncCallsInCallingThread() const;
    bool enableTSN() const;
    bool enableTSNForModule(const StringBox& moduleName) const;
    bool disableAnimationRemoveOnCompleteIos() const;
    // When true, iOS drops an animation the animator queued for a view that was recycled through the
    // view pool before the animator flushed, instead of playing it on the view's new owner. Off by
    // default while it rolls out.
    bool skipStaleAnimationsOnRecycledViewsIos() const;
    bool shouldNudgeJSThread() const;
    bool enableScopedContextStackTraceCapture() const;
    bool enableRenderRequestContextFix() const;
    // Kill switch for the bridge-function resolution teardown degrade. When true (default), a
    // native->JS resolution that races runtime teardown is reported with the distinguishable
    // kResolutionSkippedDuringTeardownErrorCode so a marshalling boundary can degrade to a no-op
    // instead of raising an uncatchable error. Set false to restore the raising behavior.
    bool enableResolutionTeardownDegrade() const;
    // When true (default), teardown drains cooperatively: worker terminate() skips forced execution
    // termination, and a disposed runtime lets in-flight/queued JS-thread work finish before teardown
    // (avoids the silent-skip that crashes an in-flight bridge call). Set false for aggressive
    // termination that stops even frozen JS, at the cost of teardown-race side effects.
    bool useCooperativeTermination() const;
    // When true (default), ~JavaScriptRuntime joins the JS thread before destroying members, so an
    // in-flight JS task can't touch a freed member during teardown. Set false to revert to the prior
    // behavior (the join becomes a hang if the JS thread is frozen; off trades that back for the
    // earlier member-order crash).
    bool joinJsThreadOnTeardown() const;
    // When true (default), off-JS-thread dispatches (async or sync) arriving after the JS queue was torn down are
    // refused up front, so the dropped task's RetainedContext is never released (and JS-backed
    // disposables never disposed) on the calling thread. Set false to restore the prior behavior.
    bool refuseDispatchAfterJsQueueTeardown() const;
    // VALDI_ENABLE_TEARDOWN_STOP_ORPHANED_WORKERS (default false). When true, a runtime's teardown marks its
    // workers (disposed ones included) as orphaned, and the workers skip their JS-thread work from then on:
    // they hold raw references to host-owned state (ResourceManager, MainThreadManager, AttributeIds) that the
    // host frees.
    bool enableTeardownStopOrphanedWorkers() const;
    bool applyManagedChildFramePadding() const;
    bool disableHitTestSyncDeadline() const;
    // Killswitch for failing deadline-bounded sync JS calls fast while an earlier one is still
    // overdue (ValueFunctionWithJSValue). Off restores one full deadline wait per call.
    bool disableSyncDeadlineCircuitBreaker() const;
    // VALDI_ENABLE_FRAMEWORK_PROTOBUF_SAFE_FIELD_SET (default true). When true, valdi_protobuf
    // Field::set retains the new value before it releases the old one (VULN-49130). Set false to
    // restore the prior order.
    bool enableProtobufSafeFieldSet() const;
    // True when VALDI_MAX_VIEW_OPERATIONS_PROCESSING_TIME > 0 (throttling enabled). Gates top-down move order in TS.
    bool useTopDownMoveOrder() const;
    // Serve module archives from a per-build pack of decompressed archives, mapped once per process, instead
    // of decompressing each archive to the heap on every load. Off deletes the pack.
    bool enableMmapModuleArchiveCacheReuse() const;
    // VALDI_ENABLE_TEARDOWN_IDLE_WORKER_EVICTION_IOS (default false). When true, iOS evicts a cached
    // worker runtime after 10s with no borrowers, destroying its JS context.
    bool enableTeardownIdleWorkerEvictionIos() const;
    // Compiles the JS files of module archives to bytecode before they are added to the pack, so later
    // processes load bytecode instead of parsing source. Needs the pack and an engine with precompilation.
    bool enableModuleArchiveBytecodeCompile() const;
    // Skips the per-module `<module>.map.json` lookup when the build ships no source maps, where every
    // lookup misses (on iOS a miss scans every loaded bundle). Off (default) keeps the lookup.
    bool skipSourceMapLookup() const;
    // Killswitch for iOS view recycling of views that have a didFinishLayout block (borderRadius,
    // boxShadow, gradients, masks, shape paths). Historically SCValdiViewNode's layout callback
    // fetched the view through the pooling-disabling public accessor, which permanently excluded
    // every such view from the pool. Off (default) keeps those views recyclable; set true to
    // restore the old behavior. Snapshotted on ViewManagerContext by RuntimeManager, never read per tree
    // or per layout.
    bool disableViewPoolingOnLayoutCallbacks() const;
    // VALDI_ENABLE_ANR_FRAME_DURATIONS (default false). When true, ANR reports say how long each attribution
    // frame has been open, at the cost of one clock read per frame push on the JS thread.
    bool enableANRFrameDurations() const;
    // VALDI_ENABLE_ANR_SAMPLING (default false). When true, the ANR detector samples the JS thread's
    // attribution while a probe waits and appends where the time went, as a tree on the lines after the message's
    // first line. [stuck-in:] and [attribution:] are unchanged, so grouping on [stuck-in:] is too.
    bool enableANRSampling() const;
    // VALDI_ANR_SAMPLING_INTERVAL_MS (default 50). Time between ANR attribution samples.
    int32_t anrSamplingIntervalMs() const;
    // VALDI_ANR_SAMPLING_MAX_SAMPLES (default 128). Most ANR attribution samples kept per window.
    int32_t anrSamplingMaxSamples() const;
    bool enableFixFlexBasisFitContent() const;
    // When true, iOS registers a native DateFormatting module so Valdi date/time formatting follows
    // NSDateFormatter (and the 24-Hour Time setting) instead of the JS locale formatter. Off by default
    // while existing iOS callers are validated.
    bool enableIosNativeDateFormatting() const;
    // Number of modules ModuleLoader.preloadBatch evaluates per JS-scheduler task before yielding.
    // 0 (default) keeps preload as a single uninterrupted task. > 0 bounds the max contiguous JS
    // occupancy during startup preload so the 5s ANR watchdog ack can run. Read via getInt.
    int32_t preloadYieldChunkSize() const;
    bool enableLiteralFactory() const;
    JavaScriptLiteralFactoryCache::Options literalFactoryOptions() const;

private:
    Shared<ITweakValueProvider> _tweakValueProvider;

    bool getConfigKey(const char* key) const;
    // The configured value when positive, otherwise `fallback`.
    int32_t getPositiveIntConfigKey(const char* key, int32_t fallback) const;
    size_t getBoundedSizeConfigKey(const char* key, size_t fallback, size_t min, size_t max) const;
};

} // namespace Valdi
