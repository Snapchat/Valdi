//
//  RuntimeManager.cpp
//  valdi-ios
//
//  Created by Simon Corsin on 1/8/19.
//

#include "valdi/runtime/RuntimeManager.hpp"
#include "valdi/RuntimeMessageHandler.hpp"
#include "valdi/runtime/Attributes/DefaultAttributeProcessors.hpp"
#include "valdi/runtime/Context/AttributionResolver.hpp"
#include "valdi/runtime/Context/ViewManagerContext.hpp"
#include "valdi/runtime/Context/ViewNodeTree.hpp"
#include "valdi/runtime/Resources/BytesAssetLoader.hpp"
#include "valdi/runtime/ValdiBuildFlags.hpp"
#include "valdi/runtime/ValdiRuntimeTweaks.hpp"
#include <yoga/Yoga.h>

#include "valdi/runtime/Resources/AssetLoaderManager.hpp"
#include "valdi/runtime/Resources/AssetsManager.hpp"
#include "valdi/runtime/Resources/ResourceManager.hpp"

#include "valdi/runtime/JavaScript/JavaScriptANRDetector.hpp"

#include "valdi_core/cpp/Utils/ContainerUtils.hpp"

#include "valdi/runtime/Debugger/DebuggerService.hpp"
#include "valdi/runtime/Interfaces/IDiskCache.hpp"
#include "valdi/runtime/Metrics/Metrics.hpp"
#include "valdi/runtime/Utils/ShutdownUtils.hpp"
#include "valdi/runtime/Views/GlobalViewFactories.hpp"
#include "valdi/runtime/Views/ViewPreloader.hpp"
#include "valdi_core/cpp/JavaScript/ModuleFactoryRegistry.hpp"
#include "valdi_core/cpp/Threading/DispatchQueue.hpp"

#include "valdi_core/ModuleFactoriesProvider.hpp"
#include "valdi_core/cpp/Utils/LoggerUtils.hpp"

#include <algorithm>
#include <cstdlib>
#include <memory>

namespace Valdi {

namespace {
constexpr const char* kTweakOverridesEnvironmentVariable = "VALDI_TWEAKS";
}

Shared<DebuggerService> createDebuggerService(bool enableDebuggerService,
                                              bool disableHotReloader,
                                              bool isStandalone,
                                              std::optional<uint32_t> debuggerPort,
                                              PlatformType platformType,
                                              const Shared<snap::valdi::RuntimeMessageHandler>& runtimeMessageHandler,
                                              const Ref<ILogger>& logger) {
    if (!enableDebuggerService) {
        return nullptr;
    }

    if constexpr (kDebuggerServiceEnabled) {
        snap::valdi_core::Platform platform;
        switch (platformType) {
            case PlatformTypeIOS:
                platform = snap::valdi_core::Platform::Ios;
                break;
            case PlatformTypeAndroid:
                platform = snap::valdi_core::Platform::Android;
                break;
            case PlatformTypeMacOS:
            case PlatformTypeWeb:
            case PlatformTypeLinux:
                platform = snap::valdi_core::Platform::Ios;
                break;
        }
        auto debuggerPortResolution = DebuggerService::resolveDebuggerPortWithDiagnostics(isStandalone, debuggerPort);
        if (debuggerPortResolution.rejectedRequestedPort.has_value()) {
            VALDI_WARN(*logger,
                       "Ignoring invalid debugger port from requestedPort: <redacted> (expected 1...65535); "
                       "trying VALDI_DEBUGGER_SERVICE_PORT, then the platform default.");
        }
        if (debuggerPortResolution.environmentError.has_value()) {
            VALDI_WARN(*logger,
                       "Ignoring invalid debugger port from VALDI_DEBUGGER_SERVICE_PORT: <redacted {} value> (expected "
                       "1...65535); using platform default {}.",
                       debuggerPortResolution.environmentError.value() == DebuggerPortEnvironmentError::OutOfRange ?
                           "out-of-range" :
                           "malformed",
                       debuggerPortResolution.port);
        }

        auto debuggerService = Valdi::makeShared<DebuggerService>(
            runtimeMessageHandler, platform, debuggerPortResolution.port, disableHotReloader, logger);
        debuggerService->postInit();
        return debuggerService.toShared();
    } else {
        return nullptr;
    }
}

class ANRDetectorListener : public IJavaScriptANRDetectorListener {
public:
    explicit ANRDetectorListener(const Shared<snap::valdi::RuntimeMessageHandler>& runtimeMessageHandler)
        : _runtimeMessageHandler(runtimeMessageHandler) {}
    ~ANRDetectorListener() override = default;

    JavaScriptANRBehavior onANR(JavaScriptANR anr) override {
        if (anr.getCapturedStacktraces().empty()) {
            _runtimeMessageHandler->onJsCrash(anr.getModuleName(), anr.getMessage(), "", true);
        } else {
            auto stackTrace = anr.getCapturedStacktraces()[0].getStackTrace().slowToString();
            _runtimeMessageHandler->onJsCrash(anr.getModuleName(), anr.getMessage(), stackTrace, true);
        }

        return JavaScriptANRBehavior::KEEP_GOING;
    }

private:
    Shared<snap::valdi::RuntimeMessageHandler> _runtimeMessageHandler;
};

RuntimeManager::RuntimeManager(const Ref<IMainThreadDispatcher>& mainThreadDispatcher,
                               IJavaScriptBridge* jsBridge,
                               const Ref<IDiskCache>& diskCache,
                               Shared<snap::valdi::Keychain> keychain,
                               const Shared<snap::valdi::RuntimeMessageHandler>& runtimeMessageHandler,
                               PlatformType platformType,
                               ThreadQoSClass jsThreadQoS,
                               const Ref<ILogger>& logger,
                               bool enableDebuggerService,
                               bool disableHotReloader,
                               bool isStandalone)
    : RuntimeManager(mainThreadDispatcher,
                     jsBridge,
                     diskCache,
                     std::move(keychain),
                     runtimeMessageHandler,
                     platformType,
                     jsThreadQoS,
                     logger,
                     enableDebuggerService,
                     disableHotReloader,
                     isStandalone,
                     std::nullopt) {}

RuntimeManager::RuntimeManager(const Ref<IMainThreadDispatcher>& mainThreadDispatcher,
                               IJavaScriptBridge* jsBridge,
                               const Ref<IDiskCache>& diskCache,
                               Shared<snap::valdi::Keychain> keychain,
                               const Shared<snap::valdi::RuntimeMessageHandler>& runtimeMessageHandler,
                               PlatformType platformType,
                               ThreadQoSClass jsThreadQoS,
                               const Ref<ILogger>& logger,
                               bool enableDebuggerService,
                               bool disableHotReloader,
                               bool isStandalone,
                               std::optional<uint32_t> debuggerPort)
    : _initStopWatch(std::make_shared<MetricsStopWatch>()),
      _yogaConfig(Valdi::Yoga::createConfig(0)),
      _debuggerService(createDebuggerService(enableDebuggerService,
                                             disableHotReloader,
                                             isStandalone,
                                             debuggerPort,
                                             platformType,
                                             runtimeMessageHandler,
                                             logger)),
      _deferredGCTask(DispatchQueue::TaskIDNull),
      _mainThreadManager(makeShared<MainThreadManager>(mainThreadDispatcher)),
      _assetLoaderManager(makeShared<AssetLoaderManager>()),
      _innerLogger(_debuggerService != nullptr ? _debuggerService->getBridgeLogger() : logger),
      _logger(makeShared<BridgeLogger>(_innerLogger)),
      _jsBridge(jsBridge),
      _diskCache(diskCache),
      _keychain(std::move(keychain)),
      _runtimeMessageHandler(runtimeMessageHandler),
      _colorPaletteManager(makeShared<ColorPaletteManager>()),
      _platformType(platformType),
      _jsThreadQoS(jsThreadQoS),
      _debuggerServiceEnabled(_debuggerService != nullptr) {
    _mainThreadManager->postInit();
    _workerQueue = DispatchQueue::create(STRING_LITERAL("Valdi Worker Thread"), ThreadQoSClassHigh);
    _anrDetector = makeShared<JavaScriptANRDetector>(_logger);
    if (runtimeMessageHandler != nullptr) {
        _anrDetector->setListener(makeShared<ANRDetectorListener>(runtimeMessageHandler));
    }

    _colorPaletteManager->setListener(this);

    if (const char* envOverrides = std::getenv(kTweakOverridesEnvironmentVariable)) {
        auto launchOverrides = TweakOverrideProvider::parse(envOverrides);
        for ([[maybe_unused]] const auto& [key, value] : launchOverrides) {
            VALDI_INFO(*_logger, "Tweak launch override {}={}", key, value);
        }
        if (!launchOverrides.empty()) {
            {
                std::lock_guard<Mutex> guard(_mutex);
                _launchTweakOverrides = std::move(launchOverrides);
            }
            applyEffectiveTweakValueProvider();
        }
    }
}

RuntimeManager::~RuntimeManager() {
    fullTeardown();
}

void RuntimeManager::postInit() {
    registerModuleFactoriesProvider(ModuleFactoryRegistry::sharedInstance());
}

void RuntimeManager::fullTeardown() {
    _colorPaletteManager->setListener(nullptr);

    if (_anrDetector != nullptr) {
        _anrDetector->stop();
        _anrDetector = nullptr;
    }
    stopDebuggerServices();
    std::vector<SharedRuntime> allRuntimes;
    {
        std::lock_guard<Mutex> lock(_mutex);
        allRuntimes = getAllRuntimes(lock);
        _runtimes.clear();
    }
    for (const auto& runtime : allRuntimes) {
        runtime->fullTeardown();
    }
    _mainThreadManager->clearAndTeardown();
    _workerQueue->flushAndTeardown();
    _debuggerService = nullptr;
}

SharedRuntime RuntimeManager::createRuntime(const Shared<IResourceLoader>& resourceLoader,
                                            double displayScale,
                                            const Ref<MainThreadManager>& mainThreadManagerOverride,
                                            std::optional<PlatformType> platformType) {
    auto runtime = Valdi::makeShared<Runtime>(_attributeIds,
                                              platformType ? platformType.value() : _platformType,
                                              mainThreadManagerOverride != nullptr ? mainThreadManagerOverride :
                                                                                     _mainThreadManager,
                                              _jsBridge,
                                              _workerQueue,
                                              _jsThreadQoS,
                                              _userSession,
                                              _keychain,
                                              resourceLoader,
                                              _assetLoaderManager,
                                              _requestManager,
                                              _colorPaletteManager,
                                              _diskCache,
                                              _yogaConfig,
                                              _runtimeMessageHandler,
                                              _anrDetector,
                                              displayScale,
                                              _debuggerService != nullptr,
                                              _logger);

    std::vector<std::shared_ptr<::snap::valdi_core::ModuleFactory>> moduleFactories;
    std::vector<RegisteredTypeConverter> typeConverters;
    std::vector<Ref<IRuntimeManagerListener>> listeners;
    Ref<AttributionResolver> attributionResolver;
    Ref<Metrics> metrics;

    bool shouldInit = true;
    bool autoRenderDisabled;
    bool atomicInitialAutoRenderStateEnabled;
    {
        std::lock_guard<Mutex> guard(_mutex);
        removeExpiredRuntimes();
        _runtimes.emplace_back(runtime);
        shouldInit = !_disableRuntimeAutoInit;
        moduleFactories = _registeredModuleFactories;
        typeConverters = _registeredTypeConverters;
        listeners = _listeners;
        attributionResolver = _attributionResolver;
        metrics = _metrics;
        autoRenderDisabled = _loadOperationsCount > 0;
        atomicInitialAutoRenderStateEnabled = _atomicInitialAutoRenderStateEnabled;
        // Apply state that has a peer RuntimeManager::set*() iterating runtimes
        // while still holding _mutex. If we read into a local and applied after
        // releasing the lock, a concurrent setter could interleave: it would
        // see the just-added runtime in its snapshot and apply the new value
        // to it, and we would then overwrite with our stale local copy.
        //
        // Runtime::set*() below only takes the ResourceManager's mutex (a
        // different one), so there is no lock-inversion risk. This mirrors how
        // the peer setters (e.g. setMmapCacheDirectory, setTweakValueProvider)
        // already operate on runtimes they iterate.
        runtime->setMmapCacheDirectory(_mmapCacheDirectory, _mmapCacheBuildVersion);
        runtime->setRuntimeTweaks(_runtimeTweaks);
        if (atomicInitialAutoRenderStateEnabled) {
            runtime->setAutoRenderDisabled(autoRenderDisabled);
        }
    }
    if (!atomicInitialAutoRenderStateEnabled) {
        runtime->setAutoRenderDisabled(autoRenderDisabled);
    }
    runtime->setMetrics(metrics);
    runtime->getContextManager().setAttributionResolver(attributionResolver);

    if (shouldInit) {
        runtime->postInit();
    }

    for (const auto& moduleFactory : moduleFactories) {
        runtime->registerNativeModuleFactory(moduleFactory);
    }

    for (const auto& typeConverter : typeConverters) {
        runtime->registerTypeConverter(typeConverter.className, typeConverter.functionPath);
    }

    for (const auto& listener : listeners) {
        listener->onRuntimeCreated(*runtime);
    }

    return runtime;
}

void RuntimeManager::attachHotReloader(const Ref<Runtime>& runtime) {
    if (_debuggerService != nullptr) {
        _debuggerService->addListener(runtime.get());
    }
}

static void applyYogaTweaks(YGConfig* yogaConfig, const ValdiRuntimeTweaks* runtimeTweaks) {
    YGConfigSetExperimentalFeatureEnabled(yogaConfig,
                                          YGExperimentalFeatureFixFlexBasisFitContent,
                                          runtimeTweaks != nullptr ? runtimeTweaks->enableFixFlexBasisFitContent() :
                                                                     false);
}

Ref<ViewManagerContext> RuntimeManager::createViewManagerContext(
    IViewManager& viewManager,
    bool enablePreloading,
    const Ref<MainThreadManager>& mainThreadManagerOverride,
    const Shared<YGConfig>& yogaConfigOverride) {
    auto viewManagerContext = makeShared<ViewManagerContext>(
        viewManager,
        _attributeIds,
        _colorPaletteManager,
        yogaConfigOverride != nullptr ? yogaConfigOverride : _yogaConfig,
        enablePreloading,
        mainThreadManagerOverride != nullptr ? mainThreadManagerOverride : _mainThreadManager,
        *_logger);

    // Held until the tweaks are applied so that a concurrent setTweakValueProvider() either sees this context or
    // has already published the tweaks read below.
    std::lock_guard<Mutex> contextsGuard(_viewManagerContextsMutex);
    _viewManagerContexts.emplace_back(viewManagerContext);

    Ref<ValdiRuntimeTweaks> runtimeTweaks;
    {
        std::lock_guard<Mutex> guard(_mutex);
        runtimeTweaks = _runtimeTweaks;
    }

    if (yogaConfigOverride != nullptr) {
        applyYogaTweaks(yogaConfigOverride.get(), runtimeTweaks.get());
        _yogaConfigOverrides.emplace_back(yogaConfigOverride);
    }

    // Seed the kill switch from the current tweaks so contexts created after the provider is set pick
    // it up; the setTweakValueProvider loop handles contexts created before it arrives.
    viewManagerContext->setApplyManagedChildFramePadding(
        runtimeTweaks != nullptr ? runtimeTweaks->applyManagedChildFramePadding() : true);
    viewManagerContext->setKeepsViewPoolingOnLayoutCallbacks(
        ViewNodeTree::shouldKeepViewPoolingOnLayoutCallbacks(runtimeTweaks.get()));

    return viewManagerContext;
}

void RuntimeManager::registerModuleFactoriesProvider(
    const Shared<snap::valdi_core::ModuleFactoriesProvider>& moduleFactoriesProvider) {
    auto moduleFactories = moduleFactoriesProvider->createModuleFactories(Valdi::Value(Valdi::strongSmallRef(this)));

    std::vector<SharedRuntime> runtimes;
    {
        std::lock_guard<Mutex> guard(_mutex);
        for (const auto& moduleFactory : moduleFactories) {
            _registeredModuleFactories.emplace_back(moduleFactory);
        }
        runtimes = getAllRuntimes(guard);
    }

    // Register the ModuleFactories to the existing Runtimes
    for (const auto& runtime : runtimes) {
        for (const auto& moduleFactory : moduleFactories) {
            runtime->registerNativeModuleFactory(moduleFactory);
        }
    }
}

void RuntimeManager::registerTypeConverter(const StringBox& className, const StringBox& functionPath) {
    std::vector<SharedRuntime> runtimes;
    {
        std::lock_guard<Mutex> guard(_mutex);
        auto& it = _registeredTypeConverters.emplace_back();
        it.className = className;
        it.functionPath = functionPath;
        runtimes = getAllRuntimes(guard);
    }

    // Register the TypeConverter to the existing Runtimes
    for (const auto& runtime : runtimes) {
        runtime->registerTypeConverter(className, functionPath);
    }
}

void RuntimeManager::startDebuggerServices() {
    if (_debuggerServiceEnabled && _jsBridge != nullptr) {
        _jsBridge->startJsDebuggerServer(*_logger);
    }
    if (kDebuggerServiceEnabled && _debuggerService != nullptr) {
        _debuggerService->start();
    }
}

void RuntimeManager::stopDebuggerServices() {
    if (_debuggerServiceEnabled && _jsBridge != nullptr) {
        _jsBridge->stopJsDebuggerServer();
    }
    if (kDebuggerServiceEnabled && _debuggerService != nullptr) {
        _debuggerService->stop();
    }
}

void RuntimeManager::applicationDidResume() {
    VALDI_INFO(*_logger, "Application did resume");
    _anrDetector->onEnterForeground();
    ModuleArchiveCache::setApplicationInForeground(true);
    startDebuggerServices();
    cancelDeferredGCTask();

    // Assets that failed a remote load while backgrounded (e.g. a transient CDN/DNS outage) stay
    // failed until a new consumer subscribes. Re-resolve them now that we are foreground and the
    // network has likely recovered, so button icons and other static assets repaint without a relaunch.
    for (const auto& runtime : getAllRuntimes()) {
        const auto& assetsManager = runtime->getResourceManager().getAssetsManager();
        if (assetsManager != nullptr) {
            assetsManager->retryFailedAssets();
        }
    }
}

void RuntimeManager::applicationWillPause() {
    VALDI_INFO(*_logger, "Application will pause");
    _anrDetector->onEnterBackground();
    ModuleArchiveCache::setApplicationInForeground(false);
    if (!_keepDebuggerServiceOnPause) {
        stopDebuggerServices();
    }
    // Long-lived trees would otherwise only report on teardown, which may never come once backgrounded.
    for (const auto& runtime : getAllRuntimes()) {
        const auto& metrics = runtime->getMetrics();
        if (metrics == nullptr) {
            continue;
        }
        for (const auto& tree : runtime->getViewNodeTreeManager().getAllRootViewNodeTrees()) {
            tree->flushViewPoolStats(*metrics);
        }
    }
    clearViewPools();
    scheduleDeferredGCTask();
}

void RuntimeManager::applicationIsLowInMemory() {
    VALDI_INFO(*_logger, "Application is low in memory");
    ModuleArchiveCache::onMemoryPressure();
    clearViewPools();
    for (const auto& runtime : getAllRuntimes()) {
        runtime->removeUnusedResources();
    }
}

void RuntimeManager::applicationWillTerminate() {
    VALDI_INFO(*_logger, "Application will terminate");
    Valdi::setApplicationShuttingDown(true);
    stopDebuggerServices();

    for (const auto& runtime : getAllRuntimes()) {
        runtime->getJavaScriptRuntime()->partialTeardown();
    }
}

void RuntimeManager::clearViewPools() {
    std::vector<Ref<ViewManagerContext>> viewManagerContexts;
    {
        std::lock_guard<Mutex> guard(_viewManagerContextsMutex);
        viewManagerContexts = _viewManagerContexts;
    }
    for (const auto& viewManagerContext : viewManagerContexts) {
        viewManagerContext->clearViewPools();
    }
}

void RuntimeManager::removeExpiredRuntimes() {
    auto it = _runtimes.begin();
    while (it != _runtimes.end()) {
        if (it->expired()) {
            it = _runtimes.erase(it);
        } else {
            it++;
        }
    }
}

void RuntimeManager::forceBindAttributes(const StringBox& className) {
    // Will lazily trigger the binding attributes if needed.
    std::vector<Ref<ViewManagerContext>> viewManagerContexts;
    {
        std::lock_guard<Mutex> guard(_viewManagerContextsMutex);
        viewManagerContexts = _viewManagerContexts;
    }

    _workerQueue->async([viewManagerContexts, className]() {
        for (const auto& viewManagerContext : viewManagerContexts) {
            viewManagerContext->getAttributesManager().getAttributesForClass(className);
        }
    });
}

std::vector<SharedRuntime> RuntimeManager::getAllRuntimes() {
    std::lock_guard<Mutex> guard(_mutex);
    return getAllRuntimes(guard);
}

std::vector<SharedRuntime> RuntimeManager::getAllRuntimes(std::lock_guard<Mutex>& /*lock*/) {
    std::vector<SharedRuntime> runtimes;
    runtimes.reserve(_runtimes.size());

    auto it = _runtimes.begin();
    while (it != _runtimes.end()) {
        if (auto runtime = it->lock()) {
            runtimes.emplace_back(std::move(runtime));
            it++;
        } else {
            it = _runtimes.erase(it);
        }
    }

    return runtimes;
}

const Ref<DispatchQueue>& RuntimeManager::getWorkerQueue() const {
    return _workerQueue;
}

const Ref<AssetLoaderManager>& RuntimeManager::getAssetLoaderManager() const {
    return _assetLoaderManager;
}

void RuntimeManager::registerBytesAssetLoader(const Ref<IDiskCache>& diskCache) {
    std::lock_guard<Mutex> guard(_mutex);
    if (_bytesAssetLoader != nullptr) {
        _assetLoaderManager->unregisterAssetLoader(_bytesAssetLoader);
    }

    _bytesAssetLoader = makeShared<BytesAssetLoader>(diskCache, _requestManager, _workerQueue, *_logger);
    _assetLoaderManager->registerAssetLoader(_bytesAssetLoader);
}

void RuntimeManager::setRequestManager(const Shared<snap::valdi_core::HTTPRequestManager>& requestManager) {
    _requestManager.set(requestManager);
}

bool RuntimeManager::debuggerServiceEnabled() const {
    return _debuggerService != nullptr;
}

std::optional<uint32_t> RuntimeManager::getDebuggerServicePort() const {
    if (_debuggerService == nullptr) {
        return std::nullopt;
    }
    return _debuggerService->getConfiguredPort();
}

void RuntimeManager::setUserSession(const StringBox& userId) {
    if (userId.isEmpty()) {
        _userSession.set(nullptr);
    } else {
        // Keep the existing UserSession instance for a same-user re-attach: downstream
        // consumers (e.g. PersistentStore) dedupe session changes by pointer, so a fresh
        // allocation for the same userId would read as a user switch and wipe their caches.
        auto currentSession = _userSession.get();
        if (currentSession != nullptr && currentSession->getUserId() == userId) {
            return;
        }
        {
            std::lock_guard<Mutex> guard(_mutex);
            if (!_userSessionAttachLatency.has_value() && _initStopWatch != nullptr) {
                _userSessionAttachLatency = _initStopWatch->elapsed();
            }
        }
        _userSession.set(Valdi::makeShared<UserSession>(userId));
        emitUserSessionAttachMetricsIfNeeded();
    }
}

MainThreadManager& RuntimeManager::getMainThreadManager() {
    return *_mainThreadManager;
}

void RuntimeManager::setDisableRuntimeAutoInit(bool disableRuntimeAutoInit) {
    _disableRuntimeAutoInit = disableRuntimeAutoInit;
}

void RuntimeManager::setApplicationId(const StringBox& applicationId) {
    if (kDebuggerServiceEnabled && _debuggerService != nullptr) {
        _debuggerService->setApplicationId(applicationId);
    }
}

void RuntimeManager::onColorPaletteManagerUpdated(const ColorPaletteManager& colorPaletteManager,
                                                  const ColorPalette& colorPalette,
                                                  bool activeColorPaletteChanged) {
#if VALDI_DEBUG_TREE_UPDATES
    std::string applyTrigger = "apply_color_attributes";

    for (const auto& runtime : getAllRuntimes()) {
        for (const auto& tree : runtime->getViewNodeTreeManager().getAllRootViewNodeTrees()) {
            tree->scheduleExclusiveUpdate(
                [treePtr = tree.get(),
                 colorPaletteRef = activeColorPaletteChanged ? colorPaletteManager.getActiveColorPalette() : nullptr,
                 colorPalettePtr = &colorPalette,
                 activeColorPaletteChanged]() {
                    auto rootViewNode = treePtr->getRootViewNode();
                    if (rootViewNode != nullptr) {
                        if (activeColorPaletteChanged) {
                            rootViewNode->setInheritedColorPalette(treePtr->getCurrentViewTransactionScope(),
                                                                   colorPaletteRef);
                        } else {
                            rootViewNode->onColorPaletteMutated(treePtr->getCurrentViewTransactionScope(),
                                                                *colorPalettePtr);
                        }
                    }
                },
                Valdi::DispatchFunction(),
                applyTrigger);
        }
    }
#else
    for (const auto& runtime : getAllRuntimes()) {
        for (const auto& tree : runtime->getViewNodeTreeManager().getAllRootViewNodeTrees()) {
            tree->scheduleExclusiveUpdate(
                [treePtr = tree.get(),
                 colorPaletteRef = activeColorPaletteChanged ? colorPaletteManager.getActiveColorPalette() : nullptr,
                 colorPalettePtr = &colorPalette,
                 activeColorPaletteChanged]() {
                    auto rootViewNode = treePtr->getRootViewNode();
                    if (rootViewNode != nullptr) {
                        if (activeColorPaletteChanged) {
                            rootViewNode->setInheritedColorPalette(treePtr->getCurrentViewTransactionScope(),
                                                                   colorPaletteRef);
                        } else {
                            rootViewNode->onColorPaletteMutated(treePtr->getCurrentViewTransactionScope(),
                                                                *colorPalettePtr);
                        }
                    }
                },
                Valdi::DispatchFunction());
        }
    }
#endif
}

Valdi::ILogger& RuntimeManager::getLogger() const {
    return *_logger;
}

void RuntimeManager::setLogListener(Weak<BridgeLoggerListener> listener) {
    _logger->setListener(listener);
}

const Ref<IDiskCache>& RuntimeManager::getDiskCache() const {
    return _diskCache;
}

const Holder<Ref<UserSession>>& RuntimeManager::getUserSession() const {
    return _userSession;
}

void RuntimeManager::setMetrics(const Ref<Metrics>& metrics) {
    {
        std::lock_guard<Mutex> guard(_mutex);
        _metrics = metrics;
        _anrDetector->setMetrics(metrics);
    }
    // The user session can be attached before the metrics sink is installed
    // (module factories are only injected when the first Runtime is created).
    emitUserSessionAttachMetricsIfNeeded();
}

void RuntimeManager::setTweakValueProvider(const Shared<ITweakValueProvider>& tweakValueProvider) {
    {
        std::lock_guard<Mutex> guard(_mutex);
        _hostTweakValueProvider = tweakValueProvider;
    }
    applyEffectiveTweakValueProvider();
}

void RuntimeManager::setTweakOverrides(TweakOverrideMap overrides) {
    {
        std::lock_guard<Mutex> guard(_mutex);
        // Hosts call this on every configuration update; an unchanged map, including none at all, must not
        // rebuild and re-push the runtime tweaks.
        if (_tweakOverrides == overrides) {
            return;
        }
        _tweakOverrides = overrides;
    }
    for ([[maybe_unused]] const auto& [key, value] : overrides) {
        VALDI_INFO(*_logger, "Tweak override {}={}", key, value);
    }
    applyEffectiveTweakValueProvider();
}

void RuntimeManager::applyEffectiveTweakValueProvider() {
    // One apply at a time, start to finish: each reads the latest provider and overrides, and the one that
    // publishes last is also the one that pushes last. _mutex alone can't give that, because it is released
    // between reading the inputs and pushing the result to the runtimes.
    std::lock_guard<Mutex> applyGuard(_tweakApplyMutex);

    std::vector<SharedRuntime> runtimes;
    Ref<ValdiRuntimeTweaks> runtimeTweaks;

    Shared<ITweakValueProvider> effectiveProvider;
    {
        std::lock_guard<Mutex> guard(_mutex);
        if (_tweakOverrides.empty() && _launchTweakOverrides.empty()) {
            effectiveProvider = _hostTweakValueProvider;
        } else {
            auto merged = _tweakOverrides;
            for (const auto& [key, value] : _launchTweakOverrides) {
                merged[key] = value;
            }
            effectiveProvider =
                makeShared<TweakOverrideProvider>(std::move(merged), _hostTweakValueProvider).toShared();
        }
    }

    if (effectiveProvider != nullptr) {
        runtimeTweaks = makeShared<ValdiRuntimeTweaks>(effectiveProvider);
    }

    {
        std::lock_guard<Mutex> guard(_mutex);
        _runtimeTweaks = runtimeTweaks;
        runtimes = getAllRuntimes(guard);
    }

    _anrDetector->setNudgeEnabled(runtimeTweaks != nullptr ? runtimeTweaks->shouldNudgeJSThread() : false);

    JavaScriptANRSamplingConfig anrSamplingConfig;
    if (runtimeTweaks != nullptr) {
        anrSamplingConfig.enabled = runtimeTweaks->enableANRSampling();
        anrSamplingConfig.interval = std::chrono::milliseconds(runtimeTweaks->anrSamplingIntervalMs());
        anrSamplingConfig.maxSamples = static_cast<size_t>(runtimeTweaks->anrSamplingMaxSamples());
    }
    _anrDetector->setSamplingConfig(anrSamplingConfig);

    std::unique_lock<Mutex> contextsGuard(_viewManagerContextsMutex);
    applyYogaTweaks(_yogaConfig.get(), runtimeTweaks.get());
    for (auto it = _yogaConfigOverrides.begin(); it != _yogaConfigOverrides.end();) {
        if (auto yogaConfigOverride = it->lock()) {
            applyYogaTweaks(yogaConfigOverride.get(), runtimeTweaks.get());
            ++it;
        } else {
            it = _yogaConfigOverrides.erase(it);
        }
    }

    auto disableAnimationRemoveOnCompleteIos =
        runtimeTweaks != nullptr ? runtimeTweaks->disableAnimationRemoveOnCompleteIos() : false;
    auto skipStaleAnimationsOnRecycledViewsIos =
        runtimeTweaks != nullptr ? runtimeTweaks->skipStaleAnimationsOnRecycledViewsIos() : false;
    auto applyManagedChildFramePadding =
        runtimeTweaks != nullptr ? runtimeTweaks->applyManagedChildFramePadding() : true;
    auto keepsViewPoolingOnLayoutCallbacks = ViewNodeTree::shouldKeepViewPoolingOnLayoutCallbacks(runtimeTweaks.get());
    for (const auto& viewManagerContext : _viewManagerContexts) {
        viewManagerContext->getViewManager().setDisableAnimationRemoveOnCompleteIos(
            disableAnimationRemoveOnCompleteIos);
        viewManagerContext->getViewManager().setSkipStaleAnimationsOnRecycledViewsIos(
            skipStaleAnimationsOnRecycledViewsIos);
        viewManagerContext->setApplyManagedChildFramePadding(applyManagedChildFramePadding);
        viewManagerContext->setKeepsViewPoolingOnLayoutCallbacks(keepsViewPoolingOnLayoutCallbacks);
    }
    contextsGuard.unlock();

    for (const auto& runtime : runtimes) {
        runtime->setRuntimeTweaks(runtimeTweaks);
    }
}

void RuntimeManager::setAtomicInitialAutoRenderStateEnabled(bool enabled) {
    std::lock_guard<Mutex> guard(_mutex);
    _atomicInitialAutoRenderStateEnabled = enabled;
}

void RuntimeManager::cancelDeferredGCTask() {
    const auto previousTaskID = swapDeferredGCTask(DispatchQueue::TaskIDNull);
    if (previousTaskID != DispatchQueue::TaskIDNull) {
        _workerQueue->cancel(previousTaskID);
    }
}

void RuntimeManager::scheduleDeferredGCTask() {
    auto weakThis = weakRef(this);
    const auto taskID = _workerQueue->asyncAfter(
        [weakThis]() {
            auto strongThis = weakThis.lock();
            if (!strongThis) {
                return;
            }
            const auto runtimes = strongThis->getAllRuntimes();
            if (runtimes.empty()) {
                return;
            }
            const bool enabledDeferredGC = runtimes[0]->getResourceManager().enableDeferredGC();
            if (!enabledDeferredGC) {
                return;
            }
            for (const auto& runtime : runtimes) {
                runtime->getJavaScriptRuntime()->performGc();
            }
        },
        std::chrono::seconds(5));

    const auto previousTaskID = swapDeferredGCTask(taskID);
    if (previousTaskID != DispatchQueue::TaskIDNull) {
        _workerQueue->cancel(previousTaskID);
    }
}

task_id_t RuntimeManager::swapDeferredGCTask(task_id_t task) {
    std::lock_guard<Mutex> guard(_mutex);
    std::swap(task, _deferredGCTask);
    return task;
}

void RuntimeManager::setJsThreadQoS(ThreadQoSClass jsThreadQoS) {
    std::lock_guard<Mutex> guard(_mutex);
    if (jsThreadQoS != _jsThreadQoS) {
        _jsThreadQoS = jsThreadQoS;
        auto runtimes = getAllRuntimes(guard);
        for (const auto& runtime : runtimes) {
            runtime->getJavaScriptRuntime()->setThreadQoS(jsThreadQoS);
        }
    }
}

void RuntimeManager::setAttributionResolver(const Ref<AttributionResolver>& attributionResolver) {
    std::lock_guard<Mutex> guard(_mutex);
    _attributionResolver = attributionResolver;
    auto runtimes = getAllRuntimes(guard);
    for (const auto& runtime : runtimes) {
        runtime->getContextManager().setAttributionResolver(attributionResolver);
    }
}

void RuntimeManager::addListener(const Ref<IRuntimeManagerListener>& listener) {
    std::vector<SharedRuntime> runtimes;
    {
        std::lock_guard<Mutex> guard(_mutex);
        _listeners.emplace_back(listener);
        runtimes = getAllRuntimes(guard);
    }

    for (const auto& runtime : runtimes) {
        listener->onRuntimeCreated(*runtime);
    }
}

void RuntimeManager::removeListener(const Ref<IRuntimeManagerListener>& listener) {
    std::lock_guard<Mutex> guard(_mutex);
    auto it = _listeners.begin();
    while (it != _listeners.end()) {
        if (*it == listener) {
            it = _listeners.erase(it);
        } else {
            it++;
        }
    }
}

void RuntimeManager::updateLoadOperationsCount(int increment) {
    std::lock_guard<Mutex> guard(_mutex);
    _loadOperationsCount += increment;

    if (_loadOperationsCount == 1 && increment > 0) {
        // Just added a new load operation. disable auto render
        for (const auto& runtime : getAllRuntimes(guard)) {
            runtime->setAutoRenderDisabled(true);
        }
    } else if (_loadOperationsCount == 0) {
        // Our load operation queue is empty, enable auto render
        for (const auto& runtime : getAllRuntimes(guard)) {
            runtime->setAutoRenderDisabled(false);
        }
    }
}

void RuntimeManager::enqueueLoadOperation(Valdi::DispatchFunction&& loadOperation) {
    if (Valdi::isApplicationShuttingDown()) {
        return;
    }
    updateLoadOperationsCount(1);

    _workerQueue->async([weakSelf = weakRef(this), loadOperation = std::move(loadOperation)]() {
        if (auto strongThis = weakSelf.lock()) {
            loadOperation();
            strongThis->updateLoadOperationsCount(-1);
        }
    });
}

void RuntimeManager::flushLoadOperations() {
    std::unique_lock<Mutex> guard(_mutex);

    while (_loadOperationsCount != 0) {
        guard.unlock();
        // Flush worker queue and try again
        _workerQueue->sync([]() {});
        guard.lock();
    }
}

JavaScriptContextMemoryStatistics RuntimeManager::dumpMemoryStatistics() {
    const auto runtimes = this->getAllRuntimes();
    JavaScriptContextMemoryStatistics stats;
    for (const auto& runtime : runtimes) {
        auto stat = runtime->getJavaScriptRuntime()->dumpMemoryStatistics();
        stats.memoryUsageBytes += stat.memoryUsageBytes;
        stats.objectsCount += stat.objectsCount;
    }

    return stats;
}

void RuntimeManager::dumpMemoryStatisticsAsync(Function<void(JavaScriptContextMemoryStatistics)> completion) {
    const auto runtimes = this->getAllRuntimes();
    if (runtimes.empty()) {
        completion(JavaScriptContextMemoryStatistics{});
        return;
    }

    // Each runtime reports its stats asynchronously on its own JS thread; accumulate lock-free
    // and invoke the caller's completion once the final runtime has reported. Using an
    // acquire-release drop on `remaining` publishes every relaxed accumulation to the last thread.
    struct AggregationState {
        std::atomic<size_t> memoryUsageBytes{0};
        std::atomic<size_t> objectsCount{0};
        std::atomic<size_t> remaining;
        Function<void(JavaScriptContextMemoryStatistics)> completion;
    };
    auto state = std::make_shared<AggregationState>();
    state->remaining.store(runtimes.size(), std::memory_order_relaxed);
    state->completion = std::move(completion);

    for (const auto& runtime : runtimes) {
        runtime->getJavaScriptRuntime()->dumpMemoryStatisticsAsync([state](JavaScriptContextMemoryStatistics stat) {
            state->memoryUsageBytes.fetch_add(stat.memoryUsageBytes, std::memory_order_relaxed);
            state->objectsCount.fetch_add(stat.objectsCount, std::memory_order_relaxed);
            if (state->remaining.fetch_sub(1, std::memory_order_acq_rel) == 1) {
                JavaScriptContextMemoryStatistics stats;
                stats.memoryUsageBytes = state->memoryUsageBytes.load(std::memory_order_relaxed);
                stats.objectsCount = state->objectsCount.load(std::memory_order_relaxed);
                state->completion(stats);
            }
        });
    }
}

void RuntimeManager::emitMetrics(void (Metrics::*emitterFunc)(const MetricsDuration&)) {
    std::shared_ptr<MetricsStopWatch> initStopWatch;
    Ref<Metrics> metrics;

    {
        std::lock_guard<Mutex> guard(_mutex);
        initStopWatch = _initStopWatch;
        metrics = _metrics;
    }

    if (metrics != nullptr && initStopWatch != nullptr) {
        (metrics.get()->*emitterFunc)(initStopWatch->elapsed());
    }
}

void RuntimeManager::emitInitMetrics() {
    emitMetrics(&Metrics::emitRuntimeManagerInitLatency);
}

void RuntimeManager::emitXpatCreateRuntimeMetrics() {
    emitMetrics(&Metrics::emitRuntimeManagerXpatInitLatency);
}

void RuntimeManager::emitIosRuntimeCreateMetrics() {
    emitMetrics(&Metrics::emitRuntimeManagerIosInitLatency);
}

void RuntimeManager::emitUserSessionReadyMetrics() {
    emitMetrics(&Metrics::emitUserSessionReadyLatency);
}

void RuntimeManager::emitUserSessionAttachMetricsIfNeeded() {
    Ref<Metrics> metrics;
    MetricsDuration latency;

    {
        std::lock_guard<Mutex> guard(_mutex);
        if (_userSessionAttachLatencyEmitted || !_userSessionAttachLatency.has_value() || _metrics == nullptr) {
            return;
        }
        _userSessionAttachLatencyEmitted = true;
        metrics = _metrics;
        latency = *_userSessionAttachLatency;
    }

    metrics->emitUserSessionAttachLatency(latency);
}

void RuntimeManager::setKeepDebuggerServiceOnPause(bool keepDebuggerServiceOnPause) {
    _keepDebuggerServiceOnPause = keepDebuggerServiceOnPause;
}

PlatformType RuntimeManager::getPlatformType() const {
    return _platformType;
}

const Ref<JavaScriptANRDetector>& RuntimeManager::getANRDetector() const {
    return _anrDetector;
}

void RuntimeManager::setMmapCacheDirectory(const Path& path, const std::string& buildVersion) {
    std::lock_guard<Mutex> guard(_mutex);
    _mmapCacheDirectory = path;
    _mmapCacheBuildVersion = buildVersion;
    for (const auto& runtime : getAllRuntimes(guard)) {
        runtime->setMmapCacheDirectory(path, buildVersion);
    }
}

VALDI_CLASS_IMPL(RuntimeManager)

} // namespace Valdi
