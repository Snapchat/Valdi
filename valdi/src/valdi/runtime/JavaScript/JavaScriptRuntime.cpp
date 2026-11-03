//
//  JavaScriptRuntime.cpp
//  ValdiRuntime
//
//  Created by Simon Corsin on 5/28/18.
//  Copyright © 2018 Snap Inc. All rights reserved.
//

#include "valdi/runtime/JavaScript/JavaScriptRuntime.hpp"

#include <boost/algorithm/string.hpp>
#include <cstdint>
#include <fmt/ostream.h>

#include "utils/platform/BuildOptions.hpp"
#include "utils/time/StopWatch.hpp"
#include "valdi/runtime/Attributes/AttributeIds.hpp"
#include "valdi/runtime/JavaScript/JSFunctionWithCallable.hpp"
#include "valdi/runtime/JavaScript/JSFunctionWithMethod.hpp"
#include "valdi/runtime/JavaScript/JSFunctionWithValueFunction.hpp"
#include "valdi/runtime/JavaScript/JavaScriptBridgedObjectLeakTracker.hpp"
#include "valdi/runtime/JavaScript/JavaScriptContextEntryPoint.hpp"
#include "valdi/runtime/JavaScript/JavaScriptErrorStackTrace.hpp"
#include "valdi/runtime/JavaScript/JavaScriptFunctionCallContext.hpp"
#include "valdi/runtime/JavaScript/JavaScriptMessagePort.hpp"
#include "valdi/runtime/JavaScript/JavaScriptModuleContainer.hpp"
#include "valdi/runtime/JavaScript/JavaScriptUtils.hpp"
#include "valdi/runtime/JavaScript/JavaScriptValueMarshaller.hpp"
#include "valdi/runtime/JavaScript/JavaScriptWorker.hpp"
#include "valdi/runtime/JavaScript/ValueFunctionWithJSValue.hpp"
#include "valdi/runtime/Resources/DirectionalAsset.hpp"
#include "valdi/runtime/Resources/PlatformSpecificAsset.hpp"
#include "valdi/runtime/Resources/ThemableAsset.hpp"
#include "valdi/runtime/Utils/MainThreadManager.hpp"
#include "valdi/runtime/ValdiRuntimeTweaks.hpp"
#include "valdi_core/JSRuntimeNativeObjectsManager.hpp"
#include "valdi_core/cpp/Constants.hpp"
#include "valdi_core/cpp/Resources/LoadedAsset.hpp"
#include "valdi_core/cpp/Resources/ResourceId.hpp"
#include "valdi_core/cpp/Utils/ConsoleLogger.hpp"
#include "valdi_core/cpp/Utils/LoggerUtils.hpp"
#include "valdi_core/cpp/Utils/Marshaller.hpp"
#include "valdi_core/cpp/Utils/ObjectPool.hpp"
#include "valdi_core/cpp/Utils/PathUtils.hpp"
#include "valdi_core/cpp/Utils/StaticString.hpp"
#include "valdi_core/cpp/Utils/StringCache.hpp"
#include "valdi_core/cpp/Utils/TimePoint.hpp"
#include "valdi_core/cpp/Utils/Trace.hpp"
#include "valdi_core/cpp/Utils/ValueArrayBuilder.hpp"
#include "valdi_core/cpp/Utils/ValueFunction.hpp"
#include "valdi_core/cpp/Utils/ValueMap.hpp"

#include "valdi/runtime/JavaScript/JavaScriptANRDetector.hpp"
#include "valdi/runtime/JavaScript/JavaScriptRuntimeDeserializers.hpp"
#include "valdi/runtime/JavaScript/Modules/JavaScriptModuleFactory.hpp"

#include "valdi/runtime/Interfaces/IDiskCache.hpp"

#include "valdi/runtime/Resources/AssetCatalog.hpp"
#include "valdi/runtime/Resources/AssetResolver.hpp"
#include "valdi/runtime/Resources/AssetsManager.hpp"
#include "valdi/runtime/Resources/ResourceManager.hpp"
#include "valdi/runtime/Resources/ValdiModuleArchive.hpp"
#include "valdi_core/cpp/Resources/Asset.hpp"

#include "valdi/runtime/CSS/CSSDocument.hpp"
#include "valdi/runtime/CSS/StyleAttributesCache.hpp"

#include "valdi/runtime/Context/ContextAttachedValdiObject.hpp"
#include "valdi/runtime/Context/ContextManager.hpp"
#include "valdi/runtime/Context/ViewManagerContext.hpp"
#include "valdi/runtime/Context/ViewNodePath.hpp"
#include "valdi/runtime/Context/ViewNodeTree.hpp"
#include "valdi/runtime/Context/ViewNodesAssetTrackerCallbackBridge.hpp"

#include "valdi/runtime/Debugger/IDaemonClient.hpp"

#include "valdi/runtime/Rendering/RenderRequest.hpp"

#include "valdi/runtime/Utils/AsyncGroup.hpp"
#include "valdi/runtime/Utils/MainThreadManager.hpp"

#include "valdi/runtime/Metrics/Metrics.hpp"

#include "utils/encoding/Base64Utils.hpp"
#include "valdi/runtime/JavaScript/JavaScriptAssetLoadObserver.hpp"
#include "valdi_core/cpp/Utils/ContainerUtils.hpp"
#include <fmt/format.h>
#include <sstream>

#if defined(__ANDROID__)
#include <malloc.h>
#elif defined(__APPLE__)
#include <mach/mach.h>
#endif

#define JS_BIND(context, exceptionTracker, jsObject, name, __function)                                                 \
    bindRuntimeFunction(context, exceptionTracker, jsObject, name, &JavaScriptRuntime::__function);                    \
    if (!(exceptionTracker)) {                                                                                         \
        return;                                                                                                        \
    }

namespace Valdi {

// static const long long kJsGarbageCollectionDelaySeconds = 2;
// Debugger-driven recordings are stopped and retained by the TypeScript handler after 20 seconds.
// Keep a separate native leak guard with enough margin that it cannot discard a handler-owned result.
constexpr int kTraceRecordingTimeoutSeconds = 30;
constexpr uint64_t kMaxJavaScriptSafeInteger = 9007199254740991ULL;

static StringBox dispatchReasonName(JsThreadDispatchReason reason);

constexpr uint64_t clampTraceDroppedEventCountForJavaScript(uint64_t value) {
    return value > kMaxJavaScriptSafeInteger ? kMaxJavaScriptSafeInteger : value;
}

static_assert(clampTraceDroppedEventCountForJavaScript(kMaxJavaScriptSafeInteger) == kMaxJavaScriptSafeInteger,
              "Exact JavaScript-safe trace drop counts must be preserved");
static_assert(clampTraceDroppedEventCountForJavaScript(kMaxJavaScriptSafeInteger + 1) == kMaxJavaScriptSafeInteger,
              "Oversized trace drop counts must be clamped before double conversion");

constexpr size_t kLoadPropertyName = 0;
constexpr size_t kUnloadAllUnusedPropertyName = 1;
constexpr size_t kIsLoadedPropertyName = 2;
constexpr size_t kUnloadPropertyName = 3;
constexpr size_t kRegisterModulePropertyName = 4;
constexpr size_t kPreloadModulePropertyName = 5;
constexpr size_t kPreloadBatchPropertyName = 6;

const ResourceId& valdiModuleResourceId() {
    static auto kValdiModuleResourceId =
        JavaScriptPathResolver::resolveResourceId(STRING_LITERAL("valdi_core/src/Valdi")).value();
    return kValdiModuleResourceId;
}

const ResourceId& symbolicatorResourceId() {
    static auto kSymbolicatorResourceId =
        JavaScriptPathResolver::resolveResourceId(STRING_LITERAL("valdi_core/src/Symbolicator")).value();
    return kSymbolicatorResourceId;
}

static ContextId getParameterAsContextId(JSFunctionNativeCallContext& callContext, size_t index) {
    return static_cast<ContextId>(callContext.getParameterAsInt(index));
}

static int64_t getMemoryUsageBytes() {
#if defined(__ANDROID__)
    // mallinfo2 is available from API 33 (Android 13) onwards.
    // __ANDROID_API__ is provided by the NDK.
#if defined(__ANDROID_API__) && __ANDROID_API__ >= 33
    struct mallinfo2 mi = mallinfo2();
    return static_cast<int64_t>(mi.uordblks);
#else
    // Fallback for older Android versions
    struct mallinfo mi = mallinfo();
    // In mallinfo, uordblks is an int (32-bit), so this may overflow at 2GB
    return static_cast<int64_t>(mi.uordblks);
#endif

#elif defined(__APPLE__)
    task_basic_info info;
    mach_msg_type_number_t count = TASK_BASIC_INFO_COUNT;
    if (task_info(mach_task_self(), TASK_BASIC_INFO, (task_info_t)&info, &count) == KERN_SUCCESS) {
        return static_cast<int64_t>(info.resident_size);
    }
    return 0;

#else
    return 0;
#endif
}

static int64_t getCurrentTimestampMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

STRING_CONST(callActionMessageName, "callAction")
STRING_CONST(callActionParameterActionKey, "action")
STRING_CONST(callActionParameterParametersKey, "parameters")

class ScopedANRAttribution {
public:
    ScopedANRAttribution(JavaScriptRuntime& runtime, const JavaScriptANRAttribution* attribution) {
        if (runtime.anrDiagnosticsActiveOnJsThread()) {
            _runtime = &runtime;
            _previous = runtime.enterANRAttribution(attribution != nullptr ? *attribution : JavaScriptANRAttribution());
        }
    }

    ~ScopedANRAttribution() {
        if (_runtime != nullptr) {
            _runtime->restoreANRAttribution(std::move(_previous));
        }
    }

    ScopedANRAttribution(const ScopedANRAttribution&) = delete;
    ScopedANRAttribution& operator=(const ScopedANRAttribution&) = delete;

private:
    JavaScriptRuntime* _runtime = nullptr;
    JavaScriptANRAttribution _previous;
};

class JavaScriptRuntimeCallable : public JSFunctionWithMethod<JavaScriptRuntime> {
public:
    JavaScriptRuntimeCallable(JavaScriptRuntime& self,
                              JSValueRef (JavaScriptRuntime::*function)(JSFunctionNativeCallContext&),
                              const ReferenceInfo& referenceInfo)
        : JSFunctionWithMethod<JavaScriptRuntime>(self, function, referenceInfo),
          _runtime(self),
          _functionName(referenceInfo.toFunctionIdentifier()) {}

    ~JavaScriptRuntimeCallable() override = default;

    JSValueRef operator()(JSFunctionNativeCallContext& callContext) noexcept override {
        // Runtime builtins run native work on the JS thread without going through
        // JSFunctionWithValueFunction, so record them for ANR attribution here.
        ScopedNativeCallActivity nativeCallActivity(&_runtime, _functionName);
        return JSFunctionWithMethod<JavaScriptRuntime>::operator()(callContext);
    }

private:
    JavaScriptRuntime& _runtime;
    StringBox _functionName;
};

class JavaScriptRuntimeTraceProxyCallable : public JSFunction {
public:
    JavaScriptRuntimeTraceProxyCallable(const StringBox& traceName,
                                        IJavaScriptContext& jsContext,
                                        const JSValue& callback)
        : _traceName(traceName),
          _referenceInfo(ReferenceInfoBuilder().withObject(nameFromJSFunction(jsContext, callback)).build()),
          _callback(JSValueRef::makeRetained(jsContext, callback)) {}

    ~JavaScriptRuntimeTraceProxyCallable() override = default;

    const ReferenceInfo& getReferenceInfo() const override {
        return _referenceInfo;
    }

    JSValueRef operator()(JSFunctionNativeCallContext& callContext) noexcept override {
        VALDI_TRACE(_traceName);
        return callContext.getContext().callObjectAsFunction(_callback.get(), callContext);
    }

private:
    StringBox _traceName;
    ReferenceInfo _referenceInfo;
    JSValueRef _callback;
};

class JSRuntimeNativeObjectsManagerImpl : public snap::valdi_core::JSRuntimeNativeObjectsManager {
public:
    JSRuntimeNativeObjectsManagerImpl(ContextManager& contextManager, Ref<Context>&& context)
        : _contextManager(contextManager), _context(context) {}

    ~JSRuntimeNativeObjectsManagerImpl() override {
        doDispose();
    }

    bool doDispose() {
        if (_context == nullptr) {
            return false;
        }
        auto context = std::move(_context);
        _contextManager.destroyContext(context);

        return true;
    }

    Valdi::Value getReachableObjectsDescription() override {
        if (_context == nullptr) {
            return Valdi::Value::undefined();
        }

        auto disposables = _context->getAllDisposables();
        ValueArrayBuilder output;
        for (auto* disposable : disposables) {
            auto* attachedObject = dynamic_cast<ContextAttachedValdiObject*>(disposable);
            if (attachedObject == nullptr) {
                continue;
            }
            auto innerObject = attachedObject->getInnerValdiObject();
            if (innerObject == nullptr) {
                continue;
            }
            output.append(Value(innerObject->getDebugDescription()));
        }

        return Value(output.build());
    }

    constexpr const Ref<Context>& getContext() const {
        return _context;
    }

private:
    ContextManager& _contextManager;
    Ref<Context> _context;
};

JavaScriptStacktraceCaptureSession::JavaScriptStacktraceCaptureSession() = default;
JavaScriptStacktraceCaptureSession::~JavaScriptStacktraceCaptureSession() = default;

void JavaScriptStacktraceCaptureSession::setCapturedStacktrace(const JavaScriptCapturedStacktrace& capturedStacktrace) {
    std::lock_guard<Mutex> lock(_mutex);
    _capturedStacktrace = {capturedStacktrace};
}

bool JavaScriptStacktraceCaptureSession::finishedCapture() const {
    std::lock_guard<Mutex> lock(_mutex);
    return _capturedStacktrace.has_value();
}

std::optional<JavaScriptCapturedStacktrace> JavaScriptStacktraceCaptureSession::getCapturedStacktrace() const {
    std::lock_guard<Mutex> lock(_mutex);
    return _capturedStacktrace;
}

JavaScriptRuntime::JavaScriptRuntime(IJavaScriptBridge& jsBridge,
                                     ResourceManager& resourceManager,
                                     const Ref<ContextManager>& contextManager,
                                     MainThreadManager& mainThreadManager,
                                     AttributeIds& attributeIds,
                                     PlatformType platformType,
                                     bool enableDebugger,
                                     ThreadQoSClass threadQoS,
                                     const Ref<JavaScriptANRDetector>& anrDetector,
                                     const Ref<ILogger>& logger,
                                     bool isWorker)
    : _javaScriptBridge(jsBridge),
      _resourceManager(resourceManager),
      _contextManager(contextManager),
      _mainThreadManager(mainThreadManager),
      _attributeIds(attributeIds),
      _logger(logger),
      _listener(nullptr),
      _anrDetector(anrDetector),
      _isDisposed(false),
      _enableDebugger(enableDebugger),
      _platformType(platformType),
      _isWorker(isWorker) {
    VALDI_DEBUG(*_logger, "Creating JavaScriptRuntime (instance ptr {})", static_cast<void*>(this));

    auto queueName = STRING_LITERAL(isWorker ? "Valdi JS Worker Thread" : "Valdi JS Thread");
    if (jsBridge.requiresDedicatedThread()) {
        _dispatchQueue = DispatchQueue::createThreaded(queueName, threadQoS);
    } else {
        _dispatchQueue = DispatchQueue::create(queueName, threadQoS);
    }

    _propertyNameIndex.set(kLoadPropertyName, "load");
    _propertyNameIndex.set(kUnloadAllUnusedPropertyName, "unloadAllUnused");
    _propertyNameIndex.set(kIsLoadedPropertyName, "isLoaded");
    _propertyNameIndex.set(kUnloadPropertyName, "unload");
    _propertyNameIndex.set(kRegisterModulePropertyName, "registerModule");
    _propertyNameIndex.set(kPreloadModulePropertyName, "preload");
    _propertyNameIndex.set(kPreloadBatchPropertyName, "preloadBatch");

    _upTime.start();
    _initLock.enter();
    _dispatchQueue->async([this]() {
        _initLock.blockingWait(); // Wait for postInit() to be called first before initializing
        this->doInitialize();
    });

    _globalContext = _contextManager->createContext(nullptr, nullptr, /* deferRender */ true);
    // Keep a +1 disposable until we complete the teardown
    _globalContext->retainDisposables();
}

void JavaScriptRuntime::postInit() {
    if (!_isWorker && _anrDetector != nullptr) {
        _anrDetector->appendTaskScheduler(this);
    }

    _contextHandler = makeShared<JavaScriptComponentContextHandler>(*this, this, *_logger);
    _initLock.leaveIfNotCompleted();

    if (auto listener = getListener()) {
        auto runtimeTweaks = listener->getRuntimeTweaks();
        if (runtimeTweaks != nullptr) {
            _dispatchQueue->setDisableSyncCallsInCallingThread(runtimeTweaks->disableSyncCallsInCallingThread());
            // Pull the termination mode here too: worker runtimes are created fresh (runtimeCreateWorker)
            // and only inherit the host's listener, not its pushed tweaks, so Runtime::setRuntimeTweaks
            // (which targets the host runtime) never reaches them. Reading it at postInit — after the
            // worker's listener is set — lets a worker honor an aggressive-termination override.
            setCooperativeTermination(runtimeTweaks->useCooperativeTermination());
            setJoinJsThreadOnTeardown(runtimeTweaks->joinJsThreadOnTeardown());
            setRefuseDispatchAfterJsQueueTeardown(runtimeTweaks->refuseDispatchAfterJsQueueTeardown());
        }
    }
}

JavaScriptRuntime::~JavaScriptRuntime() {
    VALDI_DEBUG(*_logger, "Destroying JavaScriptRuntime (instance ptr {})", static_cast<void*>(this));
    fullTeardown();

    // fullTeardown() -> teardown() early-returns without draining when the runtime is already
    // disposed, trusting a prior disposer to have quiesced the JS thread. That trust is unsafe:
    // dispatched JS-thread tasks hold the runtime only by raw pointer, so an in-flight loadJsModule can
    // still be mutating members (e.g. the lock-free _moduleResourceTracker) when the last ref drops on
    // another thread. The only off-thread join would otherwise be the _dispatchQueue member destructor,
    // which runs AFTER _moduleResourceTracker is freed (member order) -- too late. Force the (idempotent)
    // drain+join here, before any member is destroyed. Off the JS thread this joins; on it, it is a no-op.
    //
    // Gated by VALDI_JOIN_JS_THREAD_ON_TEARDOWN (default on): the join replaces the prior member-order
    // crash with a wait, so a frozen JS thread turns it into a hang instead. The flag lets that trade be
    // flipped off without a build if a frozen-JS population shows up.
    if (_joinJsThreadOnTeardown) {
        _dispatchQueue->fullTeardown();
    }
}

void JavaScriptRuntime::doInitialize() {
    if (_isDisposed || _hostTornDown) {
        return;
    }

    VALDI_TRACE("Valdi.initializeJsRuntime");

    // Preload the JS context

    auto initializeResult = initializeContext();
    if (!initializeResult) {
        onInitError("initializeContext", initializeResult.error());
        return;
    }

    _running = true;

    makeJsThreadDispatchFunction(Ref(_globalContext), [&](JavaScriptEntryParameters& jsEntry) {
        this->initializeModuleLoader(jsEntry);
        if (!jsEntry.exceptionTracker) {
            onInitError("initializeModuleLoader", jsEntry.exceptionTracker.extractError());
            return;
        }
    })();

    // onInitError() clears _running, so reaching here with it still set means the core bundles
    // evaluated successfully and ANR accounting can begin.
    if (_running) {
        _bootstrapCompleted = true;
    }
}

void JavaScriptRuntime::fullTeardown() {
    teardown(true);
}

void JavaScriptRuntime::partialTeardown() {
    teardown(false);
}

void JavaScriptRuntime::requestFullTeardown() {
    auto wasDisposed = _isDisposed.exchange(true);
    if (wasDisposed) {
        return;
    }

    // Just in case postInit() was never called
    _initLock.leaveIfNotCompleted();

    _dispatchQueue->async([self = strongSmallRef(this)]() { self->teardownOnJsThread(true); });
}

void JavaScriptRuntime::requestExecutionTermination() {
    // requestExecutionTermination() on the context only sets a sticky atomic flag (Hermes also triggers a
    // non-blocking async break), so it is safe to call while holding _mutex. Doing so keeps it mutually
    // exclusive with teardownOnJsThread(), which clears _javaScriptContext under the same lock: we never
    // hold a strong context reference past the lock, avoiding both the teardown SC_ASSERT race and a
    // wrong-thread context destruction if the dispatch queue is already torn down.
    std::lock_guard<Mutex> lock(_mutex);
    if (_isDisposed || _javaScriptContext == nullptr) {
        return;
    }
    _javaScriptContext->requestExecutionTermination();
}

void JavaScriptRuntime::teardown(bool destroyContext) {
    auto wasDisposed = _isDisposed.exchange(true);
    if (wasDisposed) {
        return;
    }

    // Just in case postInit() was never called
    _initLock.leaveIfNotCompleted();

    markWorkersHostTornDown();

    // Workers share this runtime's listener (see createWorker); detach them so a worker
    // outliving this runtime does not keep a dangling reference. A worker task holding a
    // RetainedListener keeps the listener's owner alive until the call completes.
    for (const auto& jsWorker : getAllWorkers()) {
        jsWorker->setListener(nullptr, {});
    }

    if (destroyContext) {
        _dispatchQueue->safeSync([&]() { teardownOnJsThread(true); });
    } else {
        teardownOnJsThread(false);
    }
}

void JavaScriptRuntime::teardownOnJsThread(bool destroyContext) {
    // requestFullTeardown() reaches here without going through teardown().
    markWorkersHostTornDown();

    if (_anrDetector != nullptr) {
        _anrDetector->removeTaskScheduler(this);
    }

    // Do not clear _running here. fullTeardown() below drains work that was queued before teardown,
    // and that work must run while the context is still alive (destroyed further down). Liveness is
    // gated on _javaScriptContext in makeJsThreadDispatchFunction, not on _running, so the drain
    // completes instead of silently skipping and handing callers an undefined result.
    setListener(nullptr, {});
    {
        std::lock_guard<RecursiveMutex> lock(_jsQueueTeardownMutex);
        _jsQueueTornDown = true;
    }
    _dispatchQueue->fullTeardown();

    if (!destroyContext) {
        return;
    }

    // Bridged objects should be deallocated immediately
    auto nonDeferredPool = Valdi::RefCountableAutoreleasePool::makeNonDeferred();

    _globalContext->releaseDisposables();
    _contextManager->destroyContext(_globalContext);

    _modules.clear();
    _daemonClients.clear();
    _moduleLoader = JSValueRef();
    _symbolicateFunction = Result<JSValueRef>();
    _onDaemonClientEventFunction = Result<JSValueRef>();
    _uncaughtExceptionHandler = nullptr;
    _unhandledRejectionHandler = nullptr;
    if (_contextHandler != nullptr) {
        _contextHandler->clear();
        _contextHandler = nullptr;
    }
    _runtimeDeserializers = nullptr;
    _propertyNameIndex.setContext(nullptr);

    Weak<IJavaScriptContext> weakJavaScriptContext;
    {
        std::lock_guard<Mutex> lock(_mutex);
        weakJavaScriptContext = weakRef(_javaScriptContext.get());
        _javaScriptContext = nullptr;
    }

    SC_ASSERT(weakJavaScriptContext.expired());
}

void JavaScriptRuntime::setThreadQoS(ThreadQoSClass threadQoS) {
    _dispatchQueue->setQoSClass(threadQoS);
}

void JavaScriptRuntime::setListener(Valdi::IJavaScriptRuntimeListener* listener,
                                    const Weak<SharedPtrRefCountable>& listenerOwner) {
    std::lock_guard<Mutex> guard(_listenerMutex);
    _listener = listener;
    _listenerOwner = listenerOwner;
}

JavaScriptRuntime::RetainedListener JavaScriptRuntime::getListener() const {
    std::lock_guard<Mutex> guard(_listenerMutex);
    if (_listener == nullptr) {
        return {};
    }
    auto owner = _listenerOwner.lock();
    if (owner == nullptr) {
        return {};
    }
    return {_listener, std::move(owner)};
}

void JavaScriptRuntime::bindRuntimeFunction(IJavaScriptContext& jsContext,
                                            JSExceptionTracker& exceptionTracker,
                                            const JSValueRef& jsObject,
                                            const char* functionName,
                                            JSValueRef (JavaScriptRuntime::*function)(JSFunctionNativeCallContext&)) {
    auto functionNameStr = STRING_LITERAL(functionName);
    auto objectName = STRING_LITERAL("runtime");
    auto callable = makeShared<JavaScriptRuntimeCallable>(
        *this,
        function,
        ReferenceInfoBuilder().withObject(objectName).withProperty(functionNameStr).asFunction().build());

    auto jsFunction = jsContext.newFunction(callable, exceptionTracker);
    if (!exceptionTracker) {
        return;
    }

    jsContext.setObjectProperty(
        jsObject.get(), functionNameStr.toStringView(), jsFunction.get(), true, exceptionTracker);
    if (!exceptionTracker) {
        return;
    }
}

Result<Void> JavaScriptRuntime::initializeContext() {
    VALDI_TRACE("Valdi.createJsContext");
    Ref<ValdiRuntimeTweaks> runtimeTweaks;
    if (auto listener = getListener()) {
        runtimeTweaks = listener->getRuntimeTweaks();
    }

    if (runtimeTweaks != nullptr) {
        Context::setDestroyedContextFixEnabled(runtimeTweaks->enableRenderRequestContextFix());
        MainThreadManager::setPreRasterFenceDisabled(runtimeTweaks->disablePreRasterFence());
        ValueFunctionWithJSValue::setDeadlineCircuitBreakerDisabled(runtimeTweaks->disableSyncDeadlineCircuitBreaker());
    }

    VALDI_INFO(*_logger, "Creating JSContext from engine '{}'", _javaScriptBridge.getName());

    auto jsContext = _javaScriptBridge.createJsContext(this, *_logger);

    std::unique_ptr<JavaScriptRuntimeDeserializers> runtimeDeserializers;

    IJavaScriptContextConfig config;
    config.enableRemoteDebugger = _enableDebugger;

    JSExceptionTracker exceptionTracker(*jsContext);
    jsContext->initialize(config, exceptionTracker);

    if (exceptionTracker) {
        jsContext->startDebugger(_isWorker);

        runtimeDeserializers =
            std::make_unique<JavaScriptRuntimeDeserializers>(*jsContext, _stringCache, getStyleAttributesCache());
        buildContext(*jsContext, runtimeTweaks, exceptionTracker);
    }

    if (exceptionTracker) {
        {
            std::lock_guard<Mutex> lock(_mutex);
            _javaScriptContext = std::move(jsContext);
        }
        _runtimeDeserializers = std::move(runtimeDeserializers);
        _propertyNameIndex.setContext(_javaScriptContext.get());
        return Void();
    } else {
        return exceptionTracker.extractError();
    }
}

const Ref<DispatchQueue>& JavaScriptRuntime::getJsDispatchQueue() const {
    return _dispatchQueue;
}

void JavaScriptRuntime::setValueToGlobalObject(const StringBox& name, const Value& value) {
    constexpr auto reason = JsThreadDispatchReason::SetValueToGlobalObject;
    dispatchOnJsThreadAsync(reason, [=](JavaScriptEntryParameters& entry) {
        auto globalKey = STRING_LITERAL("global");
        auto jsValueResult = valueToJSValue(entry.jsContext,
                                            value,
                                            ReferenceInfoBuilder().withObject(globalKey).withProperty(name),
                                            entry.exceptionTracker);
        if (!entry.exceptionTracker) {
            onRecoverableError("setValueToGlobalObject", entry.exceptionTracker);
            return;
        }

        auto globalObject = entry.jsContext.getGlobalObject(entry.exceptionTracker);
        if (!entry.exceptionTracker) {
            onRecoverableError("setValueToGlobalObject", entry.exceptionTracker);
            return;
        }

        entry.jsContext.setObjectProperty(
            globalObject.get(), name.toStringView(), jsValueResult.get(), true, entry.exceptionTracker);
        if (!entry.exceptionTracker) {
            onRecoverableError("setValueToGlobalObject", entry.exceptionTracker);
            return;
        }
    });
}

JSValueRef JavaScriptRuntime::runtimeOutputLog(JSFunctionNativeCallContext& callContext) {
    LogType logType;

    auto logTypeIndex = static_cast<int>(
        callContext.getContext().valueToInt(callContext.getParameter(0), callContext.getExceptionTracker()));
    CHECK_CALL_CONTEXT(callContext);

    if (logTypeIndex == 0) {
        logType = LogType::LogTypeDebug;
    } else if (logTypeIndex == 1) {
        logType = LogType::LogTypeInfo;
    } else if (logTypeIndex == 2) {
        logType = LogType::LogTypeInfo;
    } else if (logTypeIndex == 3) {
        logType = LogType::LogTypeWarn;
    } else if (logTypeIndex == 4) {
        logType = LogType::LogTypeError;
    } else {
        return callContext.throwError(Error("Invalid log type"));
    }

    if (snap::kIsAppstoreBuild && !_logger->isEnabledForType(logType)) {
        return callContext.getContext().newUndefined();
    }

    auto logContentString =
        callContext.getContext().valueToStaticString(callContext.getParameter(1), callContext.getExceptionTracker());
    CHECK_CALL_CONTEXT(callContext);

    _logger->log(logType, logContentString->toStdString());

    return callContext.getContext().newUndefined();
}

JSValueRef JavaScriptRuntime::runtimePostMessage(JSFunctionNativeCallContext& callContext) {
    auto contextId = getParameterAsContextId(callContext, 0);
    CHECK_CALL_CONTEXT(callContext);

    auto messageName = callContext.getParameterAsString(1);
    CHECK_CALL_CONTEXT(callContext);

    auto additionalParameters = callContext.getParameterAsValue(2);
    CHECK_CALL_CONTEXT(callContext);

    if (messageName == callActionMessageName()) {
        const auto& map = additionalParameters.getMap();
        if (map == nullptr) {
            return callContext.throwError(Error("Missing actionName"));
        }
        const auto& actionNameIt = map->find(callActionParameterActionKey());
        const auto& actionParametersIt = map->find(callActionParameterParametersKey());

        if (actionNameIt == map->end()) {
            return callContext.throwError(Error("Missing actionName"));
        }

        const auto& actionName = actionNameIt->second.toStringBox();

        Value actionParameters;
        if (actionParametersIt != map->end()) {
            actionParameters = actionParametersIt->second;
        }

        if (actionParameters.getArray() != nullptr) {
            dispatchOnMainThread([=]() {
                if (auto listener = getListener()) {
                    listener->receivedCallActionMessage(contextId, actionName, actionParameters.getArrayRef());
                }
            });
        } else {
            if (actionParameters.getType() != Valdi::ValueType::Null) {
                return callContext.throwError(
                    Error(STRING_FORMAT("actionParameters should be an array, got {}",
                                        Valdi::valueTypeToString(actionParameters.getType()))));
            }
            dispatchOnMainThread([=]() {
                if (auto listener = getListener()) {
                    listener->receivedCallActionMessage(contextId, actionName, nullptr);
                }
            });
        }
    } else {
        return callContext.throwError(Error(STRING_FORMAT("Unrecognized message '{}'", messageName)));
    }

    return callContext.getContext().newUndefined();
}

// NOLINTNEXTLINE(readability-convert-member-functions-to-static)
JSValueRef JavaScriptRuntime::runtimeConfigureCallback(JSFunctionNativeCallContext& callContext) {
    auto exportMode = static_cast<JSFunctionExportMode>(callContext.getParameterAsInt(0));
    CHECK_CALL_CONTEXT(callContext);

    callContext.getContext().setValueFunctionExportMode(
        callContext.getParameter(1), exportMode, callContext.getExceptionTracker());

    return callContext.getContext().newUndefined();
}

JSValueRef JavaScriptRuntime::runtimeWithCallbackAttribution(JSFunctionNativeCallContext& callContext) {
    auto callback = callContext.getParameter(1);
    if (!callContext.getContext().isValueFunction(callback)) {
        return callContext.throwError(Error("Expecting callback function"));
    }
    JSFunctionCallContext callbackContext(callContext.getContext(), nullptr, 0, callContext.getExceptionTracker());
    if (!anrDiagnosticsActiveOnJsThread()) {
        return callContext.getContext().callObjectAsFunction(callback, callbackContext);
    }
    auto attribution = callContext.getParameterAsString(0);
    CHECK_CALL_CONTEXT(callContext);
    attribution = JavaScriptANRAttribution::boundedLabel(attribution);
    ScopedNativeCallActivity activity(this, attribution);
    ScopedCallbackAttribution callbackScope(this, attribution);
    return callContext.getContext().callObjectAsFunction(callback, callbackContext);
}

JSValueRef JavaScriptRuntime::runtimeMakeANRAttributionProxy(JSFunctionNativeCallContext& callContext) {
    auto callback = callContext.getParameter(1);
    if (!anrDiagnosticsEnabled()) {
        return JSValueRef::makeRetained(callContext.getContext(), callback);
    }
    auto attribution = callContext.getParameterAsString(0);
    CHECK_CALL_CONTEXT(callContext);
    if (!callContext.getContext().isValueFunction(callback)) {
        return callContext.throwError(Error("Expecting callback function"));
    }
    auto function = makeShared<JSFunctionWithCallable>(
        ReferenceInfoBuilder().withObject(nameFromJSFunction(callContext.getContext(), callback)),
        [callback =
             JSValueRef::makeRetained(callContext.getContext(), callback)](JSFunctionNativeCallContext& context) {
            return context.getContext().callObjectAsFunction(callback.get(), context);
        },
        attribution);
    auto exportMode = callContext.getContext().getValueFunctionExportMode(callback, callContext.getExceptionTracker());
    CHECK_CALL_CONTEXT(callContext);
    JavaScriptContextEntry entry(nullptr);
    auto proxy = callContext.getContext().newFunction(function, callContext.getExceptionTracker());
    CHECK_CALL_CONTEXT(callContext);
    if (exportMode != kJSFunctionExportModeEmpty) {
        callContext.getContext().setValueFunctionExportMode(proxy.get(), exportMode, callContext.getExceptionTracker());
    }
    return proxy;
}

JSValueRef JavaScriptRuntime::runtimePerformSyncWithMainThread(JSFunctionNativeCallContext& callContext) {
    auto wrappedJsFunctionResult = callContext.getParameterAsValue(0);
    CHECK_CALL_CONTEXT(callContext);
    auto wrappedJsFunction = wrappedJsFunctionResult.getFunctionRef();
    if (wrappedJsFunction == nullptr) {
        return callContext.throwError(Error("Expecting function"));
    }

    dispatchOnMainThread([wrappedJsFunction] {
        // This wrapped function will automatically manage the main thread batch.
        (*wrappedJsFunction)(Valdi::ValueFunctionFlagsCallSync, {});
    });

    return callContext.getContext().newUndefined();
}

JSValueRef JavaScriptRuntime::runtimeCallOnMainThread(JSFunctionNativeCallContext& callContext) {
    auto wrappedFunctionResult = callContext.getParameterAsValue(0);
    CHECK_CALL_CONTEXT(callContext);
    auto wrappedFunction = wrappedFunctionResult.getFunctionRef();
    if (wrappedFunction == nullptr) {
        return callContext.throwError(Error("Expecting function"));
    }

    auto functionParametersValue = callContext.getParameterAsValue(1);
    CHECK_CALL_CONTEXT(callContext);

    if (!functionParametersValue.isArray()) {
        return callContext.throwError(Error("Expecting parameters array"));
    }

    dispatchOnMainThread([wrappedFunction, functionParametersValue] {
        const auto* functionParameters = functionParametersValue.getArray();
        (*wrappedFunction)(functionParameters->begin(), functionParameters->size());
    });

    return callContext.getContext().newUndefined();
}

JSValueRef JavaScriptRuntime::runtimeGetCurrentPlatform(JSFunctionNativeCallContext& callContext) {
    switch (_platformType) {
        case PlatformTypeAndroid:
            return callContext.getContext().newNumber(static_cast<int32_t>(1));
        case PlatformTypeIOS:
            return callContext.getContext().newNumber(static_cast<int32_t>(2));
        case PlatformTypeMacOS:
            return callContext.getContext().newNumber(static_cast<int32_t>(3));
        case PlatformTypeWeb:
            return callContext.getContext().newNumber(static_cast<int32_t>(4));
        case PlatformTypeLinux:
            return callContext.getContext().newNumber(static_cast<int32_t>(5));
    }
}

JSValueRef JavaScriptRuntime::runtimeGetBackendRenderingTypeForContextId(JSFunctionNativeCallContext& callContext) {
    auto contextId = getParameterAsContextId(callContext, 0);
    CHECK_CALL_CONTEXT(callContext);

    auto contextResult = getContextForId(contextId);
    if (!contextResult) {
        return callContext.throwError(contextResult.moveError());
    }

    const auto& viewManagerContext = contextResult.value()->getViewManagerContext();
    if (viewManagerContext == nullptr) {
        return callContext.throwError(Error("Given Context does not have a ViewManagerContext set"));
    }

    static constexpr int32_t kBackendRenderingTypeIOS = 1;
    static constexpr int32_t kBackendRenderingTypeAndroid = 2;
    static constexpr int32_t kBackendRenderingTypeSnapDrawing = 3;
    static constexpr int32_t kBackendRenderingTypeTerminal = 4;

    int32_t result;
    const auto backendType = viewManagerContext->getViewManager().getRenderingBackendType();
    if (backendType == RenderingBackendTypeSnapDrawing) {
        result = kBackendRenderingTypeSnapDrawing;
    } else if (backendType == RenderingBackendTypeTerminal) {
        result = kBackendRenderingTypeTerminal;
    } else {
        switch (viewManagerContext->getViewManager().getPlatformType()) {
            case PlatformTypeAndroid:
                result = kBackendRenderingTypeAndroid;
                break;
            case PlatformTypeIOS:
            case PlatformTypeMacOS:
            case PlatformTypeWeb:
            case PlatformTypeLinux:
                result = kBackendRenderingTypeIOS;
                break;
        }
    }

    return callContext.getContext().newNumber(result);
}

JSValueRef JavaScriptRuntime::runtimeInternString(JSFunctionNativeCallContext& callContext) {
    auto str = callContext.getParameterAsString(0);
    CHECK_CALL_CONTEXT(callContext);

    auto index = _stringCache.store(std::move(str));
    return callContext.getContext().newNumber(static_cast<int32_t>(index));
}

JSValueRef JavaScriptRuntime::runtimeGetAttributeId(JSFunctionNativeCallContext& callContext) {
    auto str = callContext.getParameterAsString(0);
    CHECK_CALL_CONTEXT(callContext);

    auto index = _attributeIds.getIdForName(str);
    return callContext.getContext().newNumber(static_cast<int32_t>(index));
}

JSValueRef JavaScriptRuntime::runtimeCreateContext(JSFunctionNativeCallContext& callContext) {
    auto jsContextHandler = callContext.getParameter(0);

    Ref<Context> context;
    if (callContext.getContext().isValueUndefined(jsContextHandler)) {
        context = _contextManager->createContext(nullptr, nullptr, /* deferRender */ true);
    } else {
        if (_defaultViewManagerContext == nullptr) {
            return callContext.throwError(Error("Cannot create context without a default ViewManagerContext"));
        }

        auto handler = Valdi::makeShared<JavaScriptComponentContextHandler>(*this, nullptr, *_logger);
        auto globalRef =
            makeShared<JSValueRefHolder>(callContext.getContext(),
                                         jsContextHandler,
                                         ReferenceInfoBuilder(callContext.getReferenceInfo()).withParameter(0).build(),
                                         callContext.getExceptionTracker(),
                                         true);
        handler->setJsContextHandler(globalRef);

        context = _contextManager->createContext(handler, _defaultViewManagerContext, /* deferRender */ true);
    }

    context->onCreate();

    auto callerContextRef = Context::currentRef();
    auto callerContextId = static_cast<int32_t>(callerContextRef->getContextId());
    auto newContextId = static_cast<int32_t>(context->getContextId());
    if (context->getParent() == nullptr && callerContextId != 1 /* Ignore root context */) {
        if (callerContextRef->getRoot()->isDestroyed() && Context::isDestroyedContextFixEnabled()) {
            VALDI_WARN(*_logger,
                       "Skipping destroyed caller root context {} when creating context {}",
                       callerContextRef->getRoot()->getContextId(),
                       newContextId);
        } else {
            VALDI_DEBUG(*_logger, "Setting context {}'s parent context to {}", newContextId, callerContextId);
            context->setParent(callerContextRef);
            callerContextRef->getRoot()->retainDisposables();
        }
    }

    return callContext.getContext().newNumber(newContextId);
}

JSValueRef JavaScriptRuntime::runtimeDestroyContext(JSFunctionNativeCallContext& callContext) {
    auto contextId = getParameterAsContextId(callContext, 0);
    CHECK_CALL_CONTEXT(callContext);

    auto context = _contextManager->getContext(contextId);
    if (context == nullptr) {
        return callContext.getContext().newUndefined();
    }

    _contextManager->destroyContext(context);
    return callContext.getContext().newUndefined();
}

JSValueRef JavaScriptRuntime::runtimeSetLayoutSpecs(JSFunctionNativeCallContext& callContext) {
    auto contextId = getParameterAsContextId(callContext, 0);
    CHECK_CALL_CONTEXT(callContext);

    auto context = _contextManager->getContext(contextId);
    if (context == nullptr) {
        return callContext.getContext().newUndefined();
    }

    auto width = callContext.getParameterAsDouble(1);
    CHECK_CALL_CONTEXT(callContext);
    auto height = callContext.getParameterAsDouble(2);
    CHECK_CALL_CONTEXT(callContext);
    auto isRTL = callContext.getParameterAsBool(3);
    CHECK_CALL_CONTEXT(callContext);

    auto listener = getListener();
    if (!listener) {
        return callContext.getContext().newUndefined();
    }

    listener->resolveViewNodeTree(context, true, true, [=](const SharedViewNodeTree& viewNodeTree) {
        if (viewNodeTree == nullptr) {
            return;
        }

        viewNodeTree->setLayoutSpecs(Size(static_cast<float>(width), static_cast<float>(height)),
                                     isRTL ? LayoutDirectionRTL : LayoutDirectionLTR);
    });

    return callContext.getContext().newUndefined();
}

JSValueRef JavaScriptRuntime::runtimeSetViewNodeAssetTracker(JSFunctionNativeCallContext& callContext) {
    auto contextId = getParameterAsContextId(callContext, 0);
    CHECK_CALL_CONTEXT(callContext);

    auto context = _contextManager->getContext(contextId);
    if (context == nullptr) {
        return callContext.getContext().newUndefined();
    }

    Ref<IViewNodesAssetTracker> assetTracker;
    const auto callbackValue = callContext.getParameter(1);
    if (!callContext.getContext().isValueUndefined(callbackValue)) {
        auto callback = callContext.getParameterAsFunction(1);
        CHECK_CALL_CONTEXT(callContext);
        assetTracker = makeShared<ViewNodesAssetTrackerCallbackBridge>(std::move(callback));
    }

    auto listener = getListener();
    if (!listener) {
        return callContext.getContext().newUndefined();
    }

    listener->resolveViewNodeTree(
        context, false, true, [assetTracker = std::move(assetTracker)](const SharedViewNodeTree& viewNodeTree) {
            if (viewNodeTree != nullptr) {
                viewNodeTree->setAssetTracker(assetTracker);
            }
        });

    return callContext.getContext().newUndefined();
}

static MeasureMode toMeasureMode(int32_t measureModeInt) {
    switch (measureModeInt) {
        case 0:
            return MeasureModeUnspecified;
        case 1:
            return MeasureModeExactly;
        case 2:
            return MeasureModeAtMost;
    }

    SC_ASSERT_FAIL("Invalid measure mode");
    return MeasureModeUnspecified;
}

JSValueRef JavaScriptRuntime::runtimeMeasureContext(JSFunctionNativeCallContext& callContext) {
    auto contextId = getParameterAsContextId(callContext, 0);
    CHECK_CALL_CONTEXT(callContext);

    auto context = _contextManager->getContext(contextId);
    if (context == nullptr) {
        return callContext.getContext().newUndefined();
    }

    auto maxWidth = callContext.getParameterAsDouble(1);
    CHECK_CALL_CONTEXT(callContext);
    auto widthMode = toMeasureMode(callContext.getParameterAsInt(2));
    CHECK_CALL_CONTEXT(callContext);
    auto maxHeight = callContext.getParameterAsDouble(3);
    CHECK_CALL_CONTEXT(callContext);
    auto heightMode = toMeasureMode(callContext.getParameterAsInt(4));
    CHECK_CALL_CONTEXT(callContext);
    auto isRTL = callContext.getParameterAsBool(5);
    CHECK_CALL_CONTEXT(callContext);

    auto listener = getListener();
    if (!listener) {
        return callContext.getContext().newUndefined();
    }

    Size measuredSize;

    listener->resolveViewNodeTree(context, false, false, [&](const SharedViewNodeTree& viewNodeTree) {
        if (viewNodeTree == nullptr) {
            return;
        }

        measuredSize = viewNodeTree->measureLayout(static_cast<float>(maxWidth),
                                                   widthMode,
                                                   static_cast<float>(maxHeight),
                                                   heightMode,
                                                   isRTL ? LayoutDirectionRTL : LayoutDirectionLTR);
    });

    auto outputWidthJS = callContext.getContext().newNumber(static_cast<double>(measuredSize.width));
    auto outputHeightJS = callContext.getContext().newNumber(static_cast<double>(measuredSize.height));

    std::initializer_list<JSValue> outputSize = {outputWidthJS.get(), outputHeightJS.get()};

    return callContext.getContext().newArrayWithValues(
        outputSize.begin(), outputSize.size(), callContext.getExceptionTracker());
}

JSValueRef JavaScriptRuntime::runtimeSubmitRenderRequest(JSFunctionNativeCallContext& callContext) {
    const auto& referenceInfo = callContext.getReferenceInfo();
    auto& exceptionTracker = callContext.getExceptionTracker();
    auto rawRequest = callContext.getParameter(0);
    CHECK_CALL_CONTEXT(callContext);
    auto callback = callContext.getParameterAsFunction(1);
    CHECK_CALL_CONTEXT(callContext);

    // JS code can execute under a context that has already been destroyed (eg. a
    // callback firing after a modal is dismissed or a component is torn down).
    // Native function bridges created in that state capture the destroyed context,
    // causing all subsequent calls through those bridges to be silently dropped.
    // This typically manifests as unresponsive UI (tap, dismiss, etc. stop working).
    //
    // The destroyed context may be either the root (Context::currentRoot()) or a
    // leaf with a living root (Context::current() is destroyed, but currentRoot()
    // is alive).
    //
    // Fix: if the current context is destroyed, temporarily override it with the
    // render request's owning component context (treeId), which is still alive.
    //
    // Gated by tweak VALDI_ENABLE_RENDER_REQUEST_CONTEXT_FIX (default: on)
    std::unique_ptr<ContextEntry> contextOverride;
    auto* currentCtx = Context::current();
    auto* currentRoot = Context::currentRoot();
    bool isCurrentContextDestroyed =
        (currentCtx != nullptr && currentCtx->isDestroyed()) || (currentRoot != nullptr && currentRoot->isDestroyed());
    if (isCurrentContextDestroyed && Context::isDestroyedContextFixEnabled()) {
        auto& jsContext = callContext.getContext();
        auto treeIdValue = jsContext.getObjectProperty(rawRequest, std::string_view("treeId"), exceptionTracker);
        CHECK_CALL_CONTEXT(callContext);
        auto treeId = static_cast<ContextId>(jsContext.valueToInt(treeIdValue.get(), exceptionTracker));
        CHECK_CALL_CONTEXT(callContext);
        auto treeContext = _contextManager->getContext(treeId);
        if (treeContext != nullptr && !treeContext->isDestroyed()) {
            VALDI_INFO(*_logger,
                       "Render request context fix: overriding destroyed context (current={}, root={}) with treeCtx={}",
                       currentCtx != nullptr ? static_cast<int>(currentCtx->getContextId()) : -1,
                       currentRoot != nullptr ? static_cast<int>(currentRoot->getContextId()) : -1,
                       treeId);
            contextOverride = std::make_unique<ContextEntry>(treeContext);
        } else {
            VALDI_WARN(*_logger,
                       "Render request context fix: destroyed context (current={}, root={}) but tree context {} is {}",
                       currentCtx != nullptr ? static_cast<int>(currentCtx->getContextId()) : -1,
                       currentRoot != nullptr ? static_cast<int>(currentRoot->getContextId()) : -1,
                       treeId,
                       treeContext == nullptr ? "null" : "also destroyed");
        }
    }

    auto renderRequest = _runtimeDeserializers->deserializeRenderRequest(rawRequest, referenceInfo, exceptionTracker);
    auto listener = getListener();
    if (exceptionTracker && listener) {
        listener->receivedRenderRequest(renderRequest);
    }
    if (callback != nullptr) {
        (*callback)();
    }
    return callContext.getContext().newUndefined();
}

JSValueRef JavaScriptRuntime::runtimeTrace(JSFunctionNativeCallContext& callContext) {
    auto traceName = callContext.getParameterAsString(0);
    CHECK_CALL_CONTEXT(callContext);

    VALDI_TRACE_META("Valdi.jsTrace", traceName);

    StringBox nativeCallName;
    if (anrDiagnosticsActiveOnJsThread()) {
        nativeCallName = anrNativeCallNameForTraceSpan(traceName);
    }
    // Nested inside the generic builtin activity so an ANR inside the traced callback names the
    // span rather than "runtime.trace".
    ScopedNativeCallActivity spanActivity(this, nativeCallName);

    auto subCallContext = callContext.makeSubContext(nullptr, 0);

    return callContext.getContext().callObjectAsFunction(callContext.getParameter(1), subCallContext);
}

// NOLINTNEXTLINE(readability-convert-member-functions-to-static)
JSValueRef JavaScriptRuntime::runtimeMakeTraceProxy(JSFunctionNativeCallContext& callContext) {
    auto traceName = callContext.getParameterAsString(0);
    CHECK_CALL_CONTEXT(callContext);

    auto callback = callContext.getParameter(1);

    JavaScriptContextEntry entry(nullptr);
    return callContext.getContext().newFunction(
        makeShared<JavaScriptRuntimeTraceProxyCallable>(traceName, callContext.getContext(), callback),
        callContext.getExceptionTracker());
}

// NOLINTNEXTLINE(readability-convert-member-functions-to-static)
JSValueRef JavaScriptRuntime::runtimeStartTraceRecording(JSFunctionNativeCallContext& callContext) {
    auto id = Tracer::shared().startRecording();

    // Schedule auto stop recording to make sure we are not leaking.
    _dispatchQueue->asyncAfter([id]() { Tracer::shared().stopRecording(id); },
                               std::chrono::seconds(kTraceRecordingTimeoutSeconds));

    return callContext.getContext().newNumber(static_cast<int32_t>(id));
}

static double traceTimePointToEpochMicroseconds(const TraceTimePoint& timePoint) {
    auto duration = timePoint.time_since_epoch();
    auto asMicroseconds = std::chrono::duration_cast<std::chrono::microseconds>(duration);
    return static_cast<double>(asMicroseconds.count());
}

static JSValueRef stopTraceRecording(JSFunctionNativeCallContext& callContext, bool includeDroppedTraceEventCount) {
    auto id = static_cast<size_t>(callContext.getParameterAsInt(0));
    CHECK_CALL_CONTEXT(callContext);

    TraceRecordingResult result;
    if (includeDroppedTraceEventCount) {
        result = Tracer::shared().stopRecordingWithStats(static_cast<size_t>(id));
    } else {
        result.traces = Tracer::shared().stopRecording(static_cast<size_t>(id));
    }
    std::sort(result.traces.begin(),
              result.traces.end(),
              [](const RecordedTrace& left, const RecordedTrace& right) -> bool { return left.start < right.start; });

    ValueArrayBuilder output;
    if (includeDroppedTraceEventCount) {
        const auto droppedTraceEventCount =
            clampTraceDroppedEventCountForJavaScript(static_cast<uint64_t>(result.droppedTraceEventCount));
        output.append(Value(static_cast<double>(droppedTraceEventCount)));
    }

    for (auto& trace : result.traces) {
        output.append(Value(StringCache::getGlobal().makeString(std::move(trace.trace))));

        output.append(Value(traceTimePointToEpochMicroseconds(trace.start)));
        output.append(Value(traceTimePointToEpochMicroseconds(trace.end)));
        output.append(Value(static_cast<int32_t>(trace.threadId)));
    }

    auto array = output.build();
    return valueToJSValue(callContext.getContext(),
                          Value(array),
                          ReferenceInfoBuilder(callContext.getReferenceInfo()).withReturnValue(),
                          callContext.getExceptionTracker());
}

// NOLINTNEXTLINE(readability-convert-member-functions-to-static)
JSValueRef JavaScriptRuntime::runtimeStopTraceRecording(JSFunctionNativeCallContext& callContext) {
    return stopTraceRecording(callContext, false);
}

// NOLINTNEXTLINE(readability-convert-member-functions-to-static)
JSValueRef JavaScriptRuntime::runtimeStopTraceRecordingWithStats(JSFunctionNativeCallContext& callContext) {
    return stopTraceRecording(callContext, true);
}

JSValueRef JavaScriptRuntime::runtimeSubmitDebugMessage(JSFunctionNativeCallContext& callContext) {
    auto debugLevel = static_cast<int32_t>(callContext.getParameterAsInt(0));
    CHECK_CALL_CONTEXT(callContext);
    auto message = callContext.getParameterAsString(1);
    CHECK_CALL_CONTEXT(callContext);

    if (auto listener = getListener()) {
        listener->onDebugMessage(debugLevel, message);
    }
    return callContext.getContext().newUndefined();
}

JSValueRef JavaScriptRuntime::runtimeOnUncaughtError(JSFunctionNativeCallContext& callContext) {
    auto errorMessage = callContext.getParameterAsString(0);
    callContext.getExceptionTracker().clearError();
    auto error =
        convertJSErrorToValdiError(callContext.getContext(),
                                   JSValueRef::makeUnretained(callContext.getContext(), callContext.getParameter(1)),
                                   nullptr);
    callContext.getExceptionTracker().clearError();
    handleUncaughtJsError(callContext.getContext(), Context::currentRef(), error.rethrow(errorMessage), false);

    return callContext.getContext().newUndefined();
}

JSValueRef JavaScriptRuntime::runtimeProtectNativeRefs(JSFunctionNativeCallContext& callContext) {
    auto contextId = getParameterAsContextId(callContext, 0);
    CHECK_CALL_CONTEXT(callContext);

    Ref<Context> context;
    if (contextId == ContextIdNull) {
        context = Context::currentRoot();
    } else {
        auto result = getContextForId(contextId);
        if (!result) {
            return callContext.throwError(result.moveError());
        }
        context = result.moveValue();
    }

    context->retainDisposables();

    auto releaseLambda =
        makeShared<JSFunctionWithCallable>(ReferenceInfoBuilder(callContext.getReferenceInfo()).withReturnValue(),
                                           [context](JSFunctionNativeCallContext& callContext) -> JSValueRef {
                                               context->releaseDisposables();
                                               return callContext.getContext().newUndefined();
                                           });

    return callContext.getContext().newFunction(releaseLambda, callContext.getExceptionTracker());
}

JSValueRef JavaScriptRuntime::runtimeGetFrameForViewId(JSFunctionNativeCallContext& callContext) {
    return handleViewNodeSpecificActionSync(
        callContext, [](ViewNode& viewNode) { return Valdi::Value(viewNode.getDirectionAgnosticFrame().toMap()); });
}

JSValueRef JavaScriptRuntime::runtimeGetNativeViewForViewId(JSFunctionNativeCallContext& callContext) {
    return handleViewNodeSpecificActionSync(callContext,
                                            [](ViewNode& viewNode) { return viewNode.toPlaformRepresentation(true); });
}

JSValueRef JavaScriptRuntime::runtimeGetLayoutDebugInfo(JSFunctionNativeCallContext& callContext) {
    return handleViewNodeSpecificActionSync(
        callContext, [](ViewNode& viewNode) { return Value(viewNode.getLayoutDebugDescription()); });
}

JSValueRef JavaScriptRuntime::runtimeGetNativeNodeForElementId(JSFunctionNativeCallContext& callContext) {
    auto contextId = getParameterAsContextId(callContext, 0);
    CHECK_CALL_CONTEXT(callContext);

    auto nodeId = static_cast<RawViewNodeId>(callContext.getParameterAsInt(1));
    CHECK_CALL_CONTEXT(callContext);

    auto context = _contextManager->getContext(contextId);
    if (context == nullptr) {
        return callContext.getContext().newUndefined();
    }

    auto listener = getListener();
    if (!listener) {
        return callContext.getContext().newUndefined();
    }

    auto output = Value::undefined();

    listener->resolveViewNodeTree(context, false, false, [&](const SharedViewNodeTree& viewNodeTree) {
        auto viewNode = viewNodeTree->getViewNode(nodeId);
        if (viewNode != nullptr) {
            output = viewNode->toPlaformRepresentation(false);
        }
    });

    return valueToJSValue(callContext.getContext(),
                          output,
                          ReferenceInfoBuilder(callContext.getReferenceInfo()).withReturnValue(),
                          callContext.getExceptionTracker());
}

JSValueRef JavaScriptRuntime::runtimeTakeElementSnapshot(JSFunctionNativeCallContext& callContext) {
    return handleViewNodeSpecificActionAsync(callContext, [](ViewNode& viewNode, Function<void(const Value&)> cb) {
        viewNode.createSnapshot(viewNode.getViewNodeTree()->getCurrentViewTransactionScope(),
                                [cb = std::move(cb)](Result<BytesView> result) {
                                    if (!result || result.value().empty()) {
                                        cb(Value::undefined());
                                        return;
                                    }

                                    auto base64 = snap::utils::encoding::binaryToBase64(result.value().data(),
                                                                                        result.value().size());

                                    cb(Value(StringCache::getGlobal().makeString(std::move(base64))));
                                });
    });
}

JSValueRef JavaScriptRuntime::runtimeGetViewNodeDebugInfo(JSFunctionNativeCallContext& callContext) {
    return handleViewNodeSpecificActionSync(
        callContext, [](ViewNode& viewNode) { return Value(viewNode.getDebugDescriptionMap()); });
}

void JavaScriptRuntime::callViewNodeActionCallback(const Shared<JSValueRefHolder>& callbackRef, const Value& result) {
    dispatchOnJsThreadAsync(callbackRef->getContext(), [=](JavaScriptEntryParameters& entryParameters) {
        auto jsResult = valueToJSValue(entryParameters.jsContext,
                                       result,
                                       ReferenceInfoBuilder(callbackRef->getReferenceInfo()),
                                       entryParameters.exceptionTracker);
        if (!entryParameters.exceptionTracker) {
            return;
        }

        auto jsValue = callbackRef->getJsValue(entryParameters.jsContext, entryParameters.exceptionTracker);
        if (!entryParameters.exceptionTracker) {
            return;
        }

        auto callContext =
            JSFunctionCallContext(entryParameters.jsContext, &jsResult, 1, entryParameters.exceptionTracker);

        entryParameters.jsContext.callObjectAsFunction(jsValue, callContext);
    });
}

JSValueRef JavaScriptRuntime::handleViewNodeSpecificAction(
    JSFunctionNativeCallContext& callContext,
    Function<void(ViewNode&, Function<void(const Value&)>)>&& handleViewNode) {
    auto contextId = getParameterAsContextId(callContext, 0);
    CHECK_CALL_CONTEXT(callContext);

    auto nodeId = static_cast<RawViewNodeId>(callContext.getParameterAsInt(1));
    CHECK_CALL_CONTEXT(callContext);

    auto callbackParameterIndex = callContext.getParameterSize() - 1;

    auto callbackRef = JSValueRefHolder::makeRetainedCallback(
        callContext.getContext(),
        callContext.getParameter(callbackParameterIndex),
        ReferenceInfoBuilder(callContext.getReferenceInfo()).withParameter(callbackParameterIndex),
        callContext.getExceptionTracker());

    auto context = _contextManager->getContext(contextId);
    if (context == nullptr) {
        return callContext.throwError(Valdi::Error(STRING_FORMAT("Could not resolve Context {}", contextId)));
    }

    auto listener = getListener();
    if (!listener) {
        return callContext.throwError(
            Valdi::Error(STRING_FORMAT("No runtime listener to resolve ViewNodeTree of Context {}", contextId)));
    }

    listener->resolveViewNodeTree(
        context,
        true,
        true,
        [self = strongSmallRef(this), callbackRef, nodeId, contextId, handleViewNode = std::move(handleViewNode)](
            const SharedViewNodeTree& viewNodeTree) {
            if (viewNodeTree == nullptr) {
                [[maybe_unused]] auto capturedContextId = contextId;
                VALDI_ERROR(*self->_logger, "Could not resolve ViewNodeTree of Context {}", capturedContextId);
                return;
            }

            viewNodeTree->withLock([&]() {
                auto viewNode = viewNodeTree->getViewNode(nodeId);
                if (viewNode != nullptr) {
                    handleViewNode(*viewNode, [self, callbackRef](const auto& result) {
                        self->callViewNodeActionCallback(callbackRef, result);
                    });
                } else {
                    self->callViewNodeActionCallback(callbackRef, Value::undefined());
                }
            });
        });

    return callContext.getContext().newUndefined();
}

JSValueRef JavaScriptRuntime::handleViewNodeSpecificActionSync(JSFunctionNativeCallContext& callContext,
                                                               Value (*handleViewNode)(ViewNode&)) {
    return handleViewNodeSpecificAction(
        callContext,
        [handleViewNode](ViewNode& viewNode,
                         Function<void(const Value&)> callback) { // NOLINT(performance-unnecessary-value-param)
            callback(handleViewNode(viewNode));
        });
}

JSValueRef JavaScriptRuntime::handleViewNodeSpecificActionAsync(JSFunctionNativeCallContext& callContext,
                                                                void (*handleViewNode)(ViewNode&,
                                                                                       Function<void(const Value&)>)) {
    return handleViewNodeSpecificAction(callContext,
                                        [handleViewNode](ViewNode& viewNode, Function<void(const Value&)> callback) {
                                            handleViewNode(viewNode, std::move(callback));
                                        });
}

// NOLINTNEXTLINE(readability-convert-member-functions-to-static)
JSValueRef JavaScriptRuntime::runtimeMakeOpaque(JSFunctionNativeCallContext& callContext) {
    return makeOpaque(callContext.getContext(),
                      callContext.getParameter(0),
                      ReferenceInfoBuilder(callContext.getReferenceInfo()).withReturnValue(),
                      callContext.getExceptionTracker());
}

// NOLINTNEXTLINE(readability-convert-member-functions-to-static)
JSValueRef JavaScriptRuntime::runtimeBytesToString(JSFunctionNativeCallContext& callContext) {
    auto convertedBytes =
        callContext.getContext().valueToTypedArray(callContext.getParameter(0), callContext.getExceptionTracker());
    CHECK_CALL_CONTEXT(callContext);

    return callContext.getContext().newStringUTF8(
        std::string_view(reinterpret_cast<const char*>(convertedBytes.data), convertedBytes.length),
        callContext.getExceptionTracker());
}

JSValueRef JavaScriptRuntime::runtimeIsModuleLoaded(JSFunctionNativeCallContext& callContext) {
    auto moduleName = callContext.getParameterAsString(0);
    CHECK_CALL_CONTEXT(callContext);

    auto moduleLoaded = _resourceManager.isBundleLoaded(moduleName);
    return callContext.getContext().newBool(moduleLoaded);
}

JSValueRef JavaScriptRuntime::runtimeGetModuleEntry(JSFunctionNativeCallContext& callContext) {
    auto moduleName = callContext.getParameterAsString(0);
    CHECK_CALL_CONTEXT(callContext);

    auto path = callContext.getParameterAsString(1);
    CHECK_CALL_CONTEXT(callContext);

    auto asString = callContext.getParameterAsBool(2);
    CHECK_CALL_CONTEXT(callContext);

    auto bundle = _resourceManager.getBundle(moduleName);

    if (bundle->hasRemoteArchiveNeedingLoad()) {
        return callContext.throwError(
            Error(STRING_FORMAT("Bundle '{}' is a remote bundle which was not loaded", moduleName)));
    }

    auto entry = bundle->getEntry(path);
    if (!entry) {
        return callContext.throwError(entry.moveError());
    }

    if (asString) {
        return callContext.getContext().newStringUTF8(entry.value().asStringView(), callContext.getExceptionTracker());
    } else {
        return newTypedArrayFromBytesView(
            callContext.getContext(), TypedArrayType::Uint8Array, entry.value(), callContext.getExceptionTracker());
    }
}

JSValueRef JavaScriptRuntime::runtimeGetModuleJsPaths(JSFunctionNativeCallContext& callContext) {
    auto moduleName = callContext.getParameterAsString(0);
    CHECK_CALL_CONTEXT(callContext);

    auto bundle = _resourceManager.getBundle(moduleName);

    if (bundle->hasRemoteArchiveNeedingLoad()) {
        return callContext.throwError(
            Error(STRING_FORMAT("Bundle '{}' is a remote bundle which was not loaded", moduleName)));
    }

    auto jsPaths = bundle->getAllJsPaths();
    auto output = callContext.getContext().newArray(jsPaths.size(), callContext.getExceptionTracker());
    CHECK_CALL_CONTEXT(callContext);

    size_t index = 0;
    for (const auto& jsPath : jsPaths) {
        auto jsPathJs =
            callContext.getContext().newStringUTF8(jsPath.toStringView(), callContext.getExceptionTracker());
        CHECK_CALL_CONTEXT(callContext);
        callContext.getContext().setObjectPropertyIndex(
            output.get(), index++, jsPathJs.get(), callContext.getExceptionTracker());
        CHECK_CALL_CONTEXT(callContext);
    }

    return output;
}

JSValueRef JavaScriptRuntime::runtimeLoadModule(JSFunctionNativeCallContext& callContext) {
    auto moduleName = callContext.getParameterAsString(0);
    CHECK_CALL_CONTEXT(callContext);

    Shared<JSValueRefHolder> callback;
    auto callbackParam = callContext.getParameter(1);
    if (callContext.getContext().isValueUndefined(callbackParam)) {
        if (!_resourceManager.isLazyModulePreloadingEnabled()) {
            // When not providing a callback, we consider it as a preload operation, which
            // we dont need if eager module preloading is enabled
            return callContext.getContext().newUndefined();
        }
    } else {
        callback = JSValueRefHolder::makeRetainedCallback(
            callContext.getContext(),
            callbackParam,
            ReferenceInfoBuilder(callContext.getReferenceInfo()).withParameter(1),
            callContext.getExceptionTracker());
    }

    _resourceManager.loadModuleAsync(
        moduleName, ResourceManagerLoadModuleType::Sources, [this, callback](const Result<Void>& result) {
            if (callback == nullptr) {
                return;
            }

            this->dispatchOnJsThreadAsync(callback->getContext(), [callback, result](JavaScriptEntryParameters& entry) {
                auto jsValue = callback->getJsValue(entry.jsContext, entry.exceptionTracker);
                if (!entry.exceptionTracker) {
                    return;
                }

                if (result) {
                    JSFunctionCallContext callContext(entry.jsContext, nullptr, 0, entry.exceptionTracker);
                    entry.jsContext.callObjectAsFunction(jsValue, callContext);
                } else {
                    auto errorString = entry.jsContext.newStringUTF8(result.error().toString(), entry.exceptionTracker);
                    if (!entry.exceptionTracker) {
                        return;
                    }

                    JSFunctionCallContext callContext(entry.jsContext, &errorString, 1, entry.exceptionTracker);
                    entry.jsContext.callObjectAsFunction(jsValue, callContext);
                }
            });
        });

    return callContext.getContext().newUndefined();
}

const char* moduleLoadModeToString(ModuleLoadMode moduleLoadMode) {
    switch (moduleLoadMode) {
        case ModuleLoadMode::JS_SOURCE:
            return "js source";
        case ModuleLoadMode::JS_BYTECODE:
            return "js bytecode";
        case ModuleLoadMode::NATIVE:
            return "native";
    }
}

JSValueRef JavaScriptRuntime::loadJsModule(IJavaScriptContext& jsContext,
                                           const StringBox& importPath,
                                           bool failOnRemoteArchive,
                                           const JSValueRef* parameters,
                                           size_t parametersLength,
                                           JSExceptionTracker& exceptionTracker) {
    VALDI_TRACE_META("Valdi.loadJsModule", importPath);
    snap::utils::time::StopWatch sw;
    sw.start();

    StringBox nativeCallName;
    if (anrDiagnosticsActiveOnJsThread()) {
        nativeCallName =
            StringCache::getGlobal().makeString(fmt::format("runtime.loadJsModule({})", importPath.toStringView()));
    }
    // Nested inside the generic builtin activity so a stall during module evaluation names the
    // module being loaded rather than just "runtime.loadJsModule".
    ScopedNativeCallActivity moduleLoadActivity(this, nativeCallName);

    auto resourceIdResult = JavaScriptPathResolver::resolveResourceId(importPath);
    if (!resourceIdResult) {
        exceptionTracker.onError(resourceIdResult.moveError());
        return jsContext.newUndefined();
    }

    auto resourceId = resourceIdResult.moveValue();

    ModuleLoadResult result;
    auto importPathStringView = importPath.toStringView();
    auto nativeModuleInfo = jsContext.getNativeModuleInfo(importPathStringView);

    int64_t moduleDuration = 0;
    int64_t childrenDuration = 0;

    int64_t moduleMemoryUsage = 0;
    int64_t childrenMemoryUsage = 0;

    if (nativeModuleInfo && _resourceManager.enableTSN() &&
        _resourceManager.enableTSNForModule(nativeModuleInfo.value().name)) {
        // TODO(simon): Add support for hot reloading native modules.
        result = loadJsModuleFromNative(jsContext, importPath, parameters, parametersLength, exceptionTracker);
    } else {
        auto bundle = _resourceManager.getBundle(resourceId.bundleName);

        if (bundle->hasRemoteArchiveNeedingLoad()) {
            auto errorMessage =
                fmt::format("Bundle '{}' is a remote bundle which was not loaded", resourceId.bundleName);

            if (failOnRemoteArchive) {
                exceptionTracker.onError(Error(StringCache::getGlobal().makeString(std::move(errorMessage))));
                return jsContext.newUndefined();
            } else {
                // We return a string for retryable errors.
                return jsContext.newStringUTF8(errorMessage, exceptionTracker);
            }
        }

        auto jsFileContent = bundle->getJs(resourceId.resourcePath);
        if (!jsFileContent) {
            exceptionTracker.onError(jsFileContent.moveError());
            return jsContext.newUndefined();
        }

        // Record memory watermark and timestamp mark before load
        auto memoryWaterMarkBefore = getMemoryUsageBytes();
        auto timestampBefore = getCurrentTimestampMs();

        // 0 if the platform does not support querying memory usage
        if (memoryWaterMarkBefore != 0) {
            _moduleResourceTracker.push_back({memoryWaterMarkBefore, 0, timestampBefore, 0});
        }

        bool parseFailed = false;
        result = loadJsModuleFromBytes(jsContext,
                                       jsFileContent.value().content,
                                       importPath,
                                       parameters,
                                       parametersLength,
                                       exceptionTracker,
                                       &parseFailed);
        // Parse errors depend only on the bytes, so they can reveal a corrupt cached archive. A runtime being torn
        // down fails evaluation for its own reasons.
        if (parseFailed && !_isDisposed) {
            _resourceManager.reportModuleParseFailure(resourceId.bundleName);
        }

        if (memoryWaterMarkBefore != 0) {
            // Compute the memory usage: watermark_after - watermark_before
            moduleMemoryUsage = getMemoryUsageBytes() - _moduleResourceTracker.back().memoryWaterMark;

            // Compute the duration: timestamp_mark_after - timestamp_mark_before
            moduleDuration = getCurrentTimestampMs() - _moduleResourceTracker.back().timestamp;

            // This module's children total (0 if no children)
            childrenMemoryUsage = _moduleResourceTracker.back().childrenMemoryUsage;
            childrenDuration = _moduleResourceTracker.back().childrenDuration;
            _moduleResourceTracker.pop_back();
            if (!_moduleResourceTracker.empty()) {
                // If we are not a top-level module, add usage to the parent module's children total
                _moduleResourceTracker.back().childrenMemoryUsage += moduleMemoryUsage;
                _moduleResourceTracker.back().childrenDuration += moduleDuration;
            }
            const auto& metrics = getMetrics();
            if (metrics != nullptr) {
                metrics->emitLoadModuleMemory(importPath, moduleMemoryUsage, moduleMemoryUsage - childrenMemoryUsage);
                metrics->emitLoadModuleDuration(importPath, moduleDuration, moduleDuration - childrenDuration);
            }
        }
    }

    if (parametersLength >= 3) {
        // require, module, exports
        // We pass the exports parameter to onModuleLoaded()
        onModuleLoaded(jsContext, resourceId, parameters[2].get(), /* isFromJsEval */ true, exceptionTracker);
    }

    if (Valdi::traceLoadModules) {
        VALDI_INFO(*_logger,
                   "Loaded JS module {} in {} (load mode: {}) own memory usage: {} total memory usage: {} own "
                   "duration: {} total duration: {}",
                   importPath,
                   sw.elapsed(),
                   moduleLoadModeToString(result.second),
                   moduleMemoryUsage - childrenMemoryUsage,
                   moduleMemoryUsage,
                   moduleDuration - childrenDuration,
                   moduleDuration);
    }

    return std::move(result.first);
}

ModuleLoadResult JavaScriptRuntime::loadJsModuleFromBytes(IJavaScriptContext& jsContext,
                                                          const BytesView& jsModule,
                                                          const StringBox& importPath,
                                                          const JSValueRef* parameters,
                                                          size_t parametersLength,
                                                          JSExceptionTracker& exceptionTracker,
                                                          bool* outParseFailed) {
    // Assign global context when loading a JS module
    JavaScriptContextEntry contextEntry(_globalContext);

    JSValueRef evalResult;
    ModuleLoadMode moduleLoadMode;

    {
        VALDI_TRACE_META(
            "Valdi.evalJsModule",
            STRING_FORMAT("importPath: {}, jsModule size: {} bytes", importPath.toStringView(), jsModule.size()));
        auto preCompiledContent = getPreCompiledJsModuleData(jsModule);

        if (preCompiledContent) {
            moduleLoadMode = ModuleLoadMode::JS_BYTECODE;
            evalResult =
                jsContext.evaluatePreCompiled(preCompiledContent.value(), importPath.toStringView(), exceptionTracker);
        } else {
            moduleLoadMode = ModuleLoadMode::JS_SOURCE;
            auto moduleSrc = jsModule.asStringView();
            auto formattedSource = formatJsModule(moduleSrc);
            evalResult = jsContext.evaluate(formattedSource, importPath.toStringView(), exceptionTracker);
        }
    }

    if (!exceptionTracker) {
        if (outParseFailed != nullptr) {
            *outParseFailed = true;
        }
        return std::make_pair(jsContext.newUndefined(), moduleLoadMode);
    }

    JSFunctionCallContext callContext(jsContext, parameters, parametersLength, exceptionTracker);
    return std::make_pair(jsContext.callObjectAsFunction(evalResult.get(), callContext), moduleLoadMode);
}

ModuleLoadResult JavaScriptRuntime::loadJsModuleFromNative(IJavaScriptContext& jsContext,
                                                           const StringBox& importPath,
                                                           const JSValueRef* parameters,
                                                           size_t parametersLength,
                                                           JSExceptionTracker& exceptionTracker) {
    // Assign global context when loading a JS module
    JavaScriptContextEntry contextEntry(_globalContext);

    JSValueRef evalResult;

    {
        VALDI_TRACE("Valdi.evalNativeModule");
        evalResult = jsContext.evaluateNative(importPath.toStringView(), exceptionTracker);
    }

    if (!exceptionTracker) {
        return std::make_pair(jsContext.newUndefined(), ModuleLoadMode::NATIVE);
    }

    JSFunctionCallContext callContext(jsContext, parameters, parametersLength, exceptionTracker);
    return std::make_pair(jsContext.callObjectAsFunction(evalResult.get(), callContext), ModuleLoadMode::NATIVE);
}

JSValueRef JavaScriptRuntime::runtimeLoadJsModule(JSFunctionNativeCallContext& callContext) {
    auto importPath = callContext.getParameterAsString(0);
    CHECK_CALL_CONTEXT(callContext);

    // The rest of the parameters are "require, module, exports"
    const auto* parameters = &callContext.getParameters()[1];
    auto parametersLength = callContext.getParameterSize() - 1;

    return loadJsModule(
        callContext.getContext(), importPath, false, parameters, parametersLength, callContext.getExceptionTracker());
}

JSValueRef JavaScriptRuntime::runtimeGetSourceMap(JSFunctionNativeCallContext& callContext) {
    auto importPath = callContext.getParameterAsString(0);
    CHECK_CALL_CONTEXT(callContext);

    auto resourceIdResult = JavaScriptPathResolver::resolveResourceId(importPath);
    if (!resourceIdResult) {
        return callContext.getContext().newUndefined();
    }

    auto resourceId = resourceIdResult.moveValue();
    auto bundle = _resourceManager.getBundle(resourceId.bundleName);
    auto jsFileContent = bundle->getJs(resourceId.resourcePath);
    if (!jsFileContent) {
        return callContext.getContext().newUndefined();
    }

    auto& jsFile = jsFileContent.value();

    if (!getPreCompiledJsModuleData(jsFile.content)) {
        static std::string_view kSourceMapPrefix = "//# sourceMappingURL=data:application/json;base64,";

        // Not a precompiled module, try to extract the source map from the script itself
        auto moduleSrc = jsFile.content.asStringView();
        auto sourceMapIndex = moduleSrc.find(kSourceMapPrefix);
        if (sourceMapIndex != std::string_view::npos) {
            auto sourceMapBase64 = moduleSrc.substr(sourceMapIndex + kSourceMapPrefix.size());
            auto endLine = sourceMapBase64.find('\n');
            if (endLine != std::string_view::npos) {
                sourceMapBase64 = sourceMapBase64.substr(0, endLine);
            }
            auto decodedSourceMapping = snap::utils::encoding::base64ToBinary(sourceMapBase64);
            return callContext.getContext().newStringUTF8(
                std::string_view(reinterpret_cast<const char*>(decodedSourceMapping.data()),
                                 decodedSourceMapping.size()),
                callContext.getExceptionTracker());
        }
    }

    if (!jsFile.sourceMap.isEmpty()) {
        return callContext.getContext().newStringUTF8(jsFile.sourceMap.toStringView(),
                                                      callContext.getExceptionTracker());
    }

    // No source map available
    return callContext.getContext().newUndefined();
}

JSValueRef JavaScriptRuntime::runtimeGetCSSModule(JSFunctionNativeCallContext& callContext) {
    auto cssModulePath = callContext.getParameterAsString(0);
    CHECK_CALL_CONTEXT(callContext);

    auto resourceIdResult = JavaScriptPathResolver::resolveResourceId(cssModulePath);
    if (!resourceIdResult) {
        return callContext.throwError(resourceIdResult.moveError());
    }

    auto resourceId = resourceIdResult.moveValue();

    auto bundle = _resourceManager.getBundle(resourceId.bundleName);

    auto cssDocumentResult = bundle->getCSSDocument(resourceId.resourcePath, _attributeIds);
    if (!cssDocumentResult) {
        return callContext.throwError(cssDocumentResult.moveError());
    }

    auto cssDocument = cssDocumentResult.moveValue();

    static auto kFunctionName = STRING_LITERAL("getRule");

    auto lambdaFunction = makeShared<JSFunctionWithCallable>(
        ReferenceInfoBuilder(callContext.getReferenceInfo()).withProperty(kFunctionName),
        [cssDocument](JSFunctionNativeCallContext& callContext) -> JSValueRef {
            auto ruleName = callContext.getParameterAsString(0);
            CHECK_CALL_CONTEXT(callContext);

            auto attributes = cssDocument->getAttributesForClass(ruleName);
            if (!attributes) {
                return callContext.throwError(attributes.moveError());
            }

            return makeWrappedObject(
                callContext.getContext(), attributes.value(), callContext.getExceptionTracker(), false);
        });

    auto jsGetRuleFunction = callContext.getContext().newFunction(lambdaFunction, callContext.getExceptionTracker());
    CHECK_CALL_CONTEXT(callContext);

    auto jsCssDocument =
        makeWrappedObject(callContext.getContext(), cssDocument, callContext.getExceptionTracker(), false);
    CHECK_CALL_CONTEXT(callContext);

    callContext.getContext().setObjectProperty(jsCssDocument.get(),
                                               kFunctionName.toStringView(),
                                               jsGetRuleFunction.get(),
                                               true,
                                               callContext.getExceptionTracker());
    CHECK_CALL_CONTEXT(callContext);

    return jsCssDocument;
}

JSValueRef JavaScriptRuntime::runtimeCreateCSSRule(JSFunctionNativeCallContext& callContext) {
    auto attributesResult = callContext.getParameterAsValue(0);
    CHECK_CALL_CONTEXT(callContext);

    auto attributes = attributesResult.getMapRef();
    if (attributes == nullptr) {
        return callContext.throwError(Error("Invalid attributes"));
    }

    auto index = getStyleAttributesCache().resolveAttributesIndex(attributes);

    return callContext.getContext().newNumber(static_cast<int32_t>(index));
}

JSValueRef JavaScriptRuntime::runtimeMakeAssetFromBytes(JSFunctionNativeCallContext& callContext) {
    auto assetBytes = callContext.getParameterAsBytesView(0);
    CHECK_CALL_CONTEXT(callContext);

    auto asset = _resourceManager.getAssetsManager()->createAssetWithBytes(assetBytes);

    return makeWrappedObject(callContext.getContext(), asset, callContext.getExceptionTracker(), false);
}

// NOLINTNEXTLINE(readability-convert-member-functions-to-static)
JSValueRef JavaScriptRuntime::runtimeMakeAssetFromUrl(JSFunctionNativeCallContext& callContext) {
    auto assetUrl = callContext.getParameterAsString(0);
    CHECK_CALL_CONTEXT(callContext);

    auto asset = _resourceManager.getAssetsManager()->getAsset(AssetKey(assetUrl));

    return makeWrappedObject(callContext.getContext(), asset, callContext.getExceptionTracker(), false);
}

JSValueRef JavaScriptRuntime::runtimeMakeDirectionalAsset(JSFunctionNativeCallContext& callContext) {
    auto ltrAssetValue = callContext.getParameterAsValue(0);
    CHECK_CALL_CONTEXT(callContext);
    auto rtlAssetValue = callContext.getParameterAsValue(1);
    CHECK_CALL_CONTEXT(callContext);

    auto ltrAsset = AssetResolver::resolve(_resourceManager, ltrAssetValue);
    auto rtlAsset = AssetResolver::resolve(_resourceManager, rtlAssetValue);

    if (ltrAsset == nullptr || rtlAsset == nullptr) {
        return callContext.throwError(Error("Directional assets can only be created from URL or Valdi assets"));
    }

    auto asset = makeShared<DirectionalAsset>(ltrAsset, rtlAsset);

    return makeWrappedObject(callContext.getContext(), asset, callContext.getExceptionTracker(), false);
}

JSValueRef JavaScriptRuntime::runtimeMakePlatformSpecificAsset(JSFunctionNativeCallContext& callContext) {
    auto defaultAssetValue = callContext.getParameterAsValue(0);
    CHECK_CALL_CONTEXT(callContext);
    auto platformSpecificAssetsMapValue = callContext.getParameterAsValue(1);
    CHECK_CALL_CONTEXT(callContext);

    auto platformSpecificAssets = platformSpecificAssetsMapValue.getMapRef();
    if (platformSpecificAssets == nullptr) {
        return callContext.throwError(Error("Invalid platform specific assets object specified"));
    }

    auto defaultAsset = AssetResolver::resolve(_resourceManager, defaultAssetValue);

    Ref<Asset> iOSAsset;
    Ref<Asset> androidAsset;

    auto iosAssetValue = platformSpecificAssetsMapValue.getMapValue("ios");
    if (!iosAssetValue.isNullOrUndefined()) {
        iOSAsset = AssetResolver::resolve(_resourceManager, iosAssetValue);
    }
    auto androidAssetValue = platformSpecificAssetsMapValue.getMapValue("android");
    if (!androidAssetValue.isNullOrUndefined()) {
        androidAsset = AssetResolver::resolve(_resourceManager, androidAssetValue);
    }

    if (defaultAsset == nullptr || ((iOSAsset == nullptr) && (androidAsset == nullptr))) {
        return callContext.throwError(
            Error("Platform specific assets can only be created from URL or Valdi assets. They also require a "
                  "default asset, and at least one iOS or Android asset specified"));
    }

    auto asset = makeShared<PlatformSpecificAsset>(defaultAsset, iOSAsset, androidAsset);

    return makeWrappedObject(callContext.getContext(), asset, callContext.getExceptionTracker(), false);
}

JSValueRef JavaScriptRuntime::runtimeMakeThemableAsset(JSFunctionNativeCallContext& callContext) {
    auto assetsByColorPaletteValue = callContext.getParameterAsValue(0);
    CHECK_CALL_CONTEXT(callContext);

    auto assetsByColorPaletteMap = assetsByColorPaletteValue.getMapRef();
    if (assetsByColorPaletteMap == nullptr || assetsByColorPaletteMap->empty()) {
        return callContext.throwError(Error("Invalid themable assets object specified"));
    }

    FlatMap<StringBox, Ref<Asset>> assetsByColorPalette;
    for (const auto& assetByColorPalette : *assetsByColorPaletteMap) {
        auto asset = AssetResolver::resolve(_resourceManager, assetByColorPalette.second);
        if (asset == nullptr) {
            return callContext.throwError(Error("Themable assets can only be created from URL or Valdi assets"));
        }

        assetsByColorPalette[assetByColorPalette.first] = asset;
    }

    auto asset = makeShared<ThemableAsset>(std::move(assetsByColorPalette));

    return makeWrappedObject(callContext.getContext(), asset, callContext.getExceptionTracker(), false);
}

JSValueRef JavaScriptRuntime::runtimeGetLoadedAssetMetadata(JSFunctionNativeCallContext& callContext) {
    auto loadedAsset = castOrNull<LoadedAsset>(callContext.getParameterAsWrappedObject(0));
    CHECK_CALL_CONTEXT(callContext);

    if (loadedAsset == nullptr) {
        return callContext.throwError(Error("Invalid loaded asset"));
    }

    auto metadata = loadedAsset->getMetadata();

    return valueToJSValue(
        callContext.getContext(), metadata, ReferenceInfoBuilder(), callContext.getExceptionTracker());
}

JSValueRef JavaScriptRuntime::runtimeAddAssetLoadObserver(JSFunctionNativeCallContext& callContext) {
    auto assetValue = callContext.getParameterAsValue(0);
    CHECK_CALL_CONTEXT(callContext);

    auto observerCallback = callContext.getParameterAsFunction(1);
    CHECK_CALL_CONTEXT(callContext);

    auto outputType = callContext.getParameterAsInt(2);
    CHECK_CALL_CONTEXT(callContext);

    auto preferredWidth = callContext.getParameterAsInt(3);
    CHECK_CALL_CONTEXT(callContext);

    auto preferredHeight = callContext.getParameterAsInt(4);
    CHECK_CALL_CONTEXT(callContext);

    auto asset = AssetResolver::resolve(_resourceManager, assetValue);

    if (asset == nullptr) {
        return callContext.throwError(Error("Cannot resolve asset"));
    }

    auto observer = makeShared<JavaScriptAssetLoadObserver>(observerCallback);
    auto unsubscribeFunc = makeShared<AssetLoadObserverUnsubscribeFunc>(asset, observer);

    asset->addLoadObserver(observer,
                           static_cast<snap::valdi_core::AssetOutputType>(outputType),
                           preferredWidth,
                           preferredHeight,
                           Valdi::Value::undefined());

    return callContext.getContext().newFunction(unsubscribeFunc, callContext.getExceptionTracker());
}

JSValueRef JavaScriptRuntime::runtimeGetAssets(JSFunctionNativeCallContext& callContext) {
    auto catalogPathResult = callContext.getParameterAsString(0);
    CHECK_CALL_CONTEXT(callContext);
    auto resourceIdResult = JavaScriptPathResolver::resolveResourceId(catalogPathResult);
    if (!resourceIdResult) {
        return callContext.throwError(resourceIdResult.moveError());
    }

    auto resourceId = resourceIdResult.moveValue();

    auto bundle = _resourceManager.getBundle(resourceId.bundleName);

    auto assetCatalogResult = bundle->getAssetCatalog(resourceId.resourcePath);
    if (!assetCatalogResult) {
        return callContext.throwError(assetCatalogResult.moveError());
    }

    const auto& assets = assetCatalogResult.value()->getAssets();

    auto assetsArray = callContext.getContext().newArray(assets.size(), callContext.getExceptionTracker());
    CHECK_CALL_CONTEXT(callContext);

    auto pathPrefix = resourceId.bundleName.append(":");

    auto widthName = callContext.getContext().newPropertyName("width");
    auto heightName = callContext.getContext().newPropertyName("height");
    auto pathName = callContext.getContext().newPropertyName("path");

    size_t i = 0;
    for (const auto& assetSpecs : assets) {
        auto path = pathPrefix.append(assetSpecs.getName());

        auto pathResult =
            callContext.getContext().newStringUTF8(path.toStringView(), callContext.getExceptionTracker());
        CHECK_CALL_CONTEXT(callContext);

        switch (assetSpecs.getType()) {
            case AssetSpecsType::IMAGE: {
                auto asset = _resourceManager.getAssetsManager()->getAsset(AssetKey(bundle, assetSpecs.getName()));

                auto wrappedObject =
                    makeWrappedObject(callContext.getContext(), asset, callContext.getExceptionTracker(), false);
                CHECK_CALL_CONTEXT(callContext);

                auto assetWidth = callContext.getContext().newNumber(static_cast<int32_t>(assetSpecs.getWidth()));
                auto assetHeight = callContext.getContext().newNumber(static_cast<int32_t>(assetSpecs.getHeight()));

                callContext.getContext().setObjectProperty(
                    wrappedObject.get(), widthName.get(), assetWidth.get(), callContext.getExceptionTracker());
                CHECK_CALL_CONTEXT(callContext);

                callContext.getContext().setObjectProperty(
                    wrappedObject.get(), heightName.get(), assetHeight.get(), callContext.getExceptionTracker());
                CHECK_CALL_CONTEXT(callContext);

                callContext.getContext().setObjectProperty(
                    wrappedObject.get(), pathName.get(), pathResult.get(), callContext.getExceptionTracker());
                CHECK_CALL_CONTEXT(callContext);

                callContext.getContext().setObjectPropertyIndex(
                    assetsArray.get(), i++, wrappedObject.get(), callContext.getExceptionTracker());
                CHECK_CALL_CONTEXT(callContext);
            } break;
            case AssetSpecsType::FONT: {
                callContext.getContext().setObjectPropertyIndex(
                    assetsArray.get(), i++, pathResult.get(), callContext.getExceptionTracker());
                CHECK_CALL_CONTEXT(callContext);
            } break;
            case AssetSpecsType::UNKNOWN:
                break;
        }
    }

    return assetsArray;
}

JSValueRef JavaScriptRuntime::runtimeConfigureColorPalette(JSFunctionNativeCallContext& callContext) {
    if (!_isWorker) {
        auto name = callContext.getParameterAsString(0);
        CHECK_CALL_CONTEXT(callContext);
        auto colorPaletteMap = callContext.getParameterAsValue(1);
        CHECK_CALL_CONTEXT(callContext);

        dispatchOnMainThread([weakSelf = weakRef(this), name, colorPaletteMap = std::move(colorPaletteMap)]() {
            auto self = weakSelf.lock();
            if (self != nullptr) {
                if (auto listener = self->getListener()) {
                    listener->configureColorPalette(name, colorPaletteMap);
                }
            }
        });
    }
    return callContext.getContext().newUndefined();
}

JSValueRef JavaScriptRuntime::runtimeSetColorPalette(JSFunctionNativeCallContext& callContext) {
    if (!_isWorker) {
        auto colorPaletteMap = callContext.getParameterAsValue(0);
        CHECK_CALL_CONTEXT(callContext);

        dispatchOnMainThread([weakSelf = weakRef(this), colorPaletteMap = std::move(colorPaletteMap)]() {
            auto self = weakSelf.lock();
            if (self != nullptr) {
                if (auto listener = self->getListener()) {
                    listener->configureColorPalette(STRING_LITERAL("default"), colorPaletteMap);
                    listener->setActiveColorPalette(STRING_LITERAL("default"));
                }
            }
        });
    }
    return callContext.getContext().newUndefined();
}

JSValueRef JavaScriptRuntime::runtimeSetActiveColorPalette(JSFunctionNativeCallContext& callContext) {
    if (!_isWorker) {
        auto name = callContext.getParameterAsString(0);
        CHECK_CALL_CONTEXT(callContext);

        dispatchOnMainThread([weakSelf = weakRef(this), name]() {
            auto self = weakSelf.lock();
            if (self != nullptr) {
                if (auto listener = self->getListener()) {
                    listener->setActiveColorPalette(name);
                }
            }
        });
    }
    return callContext.getContext().newUndefined();
}

JSValueRef JavaScriptRuntime::runtimeOnMainThreadIdle(JSFunctionNativeCallContext& callContext) {
    auto callback = callContext.getParameterAsFunction(0);
    CHECK_CALL_CONTEXT(callContext);

    _mainThreadManager.onIdle(callback);

    return callContext.getContext().newUndefined();
}

JSValueRef JavaScriptRuntime::runtimeScheduleWorkItem(JSFunctionNativeCallContext& callContext) {
    bool interruptible = false;
    auto func =
        JSValueRefHolder::makeRetainedCallback(callContext.getContext(),
                                               callContext.getParameter(0),
                                               ReferenceInfoBuilder(callContext.getReferenceInfo()).withParameter(0),
                                               callContext.getExceptionTracker());
    int64_t delayResult = 0;
    if (callContext.getParameterSize() > 1) {
        delayResult = callContext.getParameterAsInt(1);
        CHECK_CALL_CONTEXT(callContext);
    }
    if (callContext.getParameterSize() > 2) {
        interruptible = callContext.getParameterAsBool(2);
        CHECK_CALL_CONTEXT(callContext);
    }

    auto delayMs = std::chrono::milliseconds(static_cast<int64_t>(delayResult));

    auto funcContext = func->getContext();
    auto dispatchAttribution =
        anrDiagnosticsEnabled() ? dispatchReasonName(JsThreadDispatchReason::ScheduleWorkItem) : StringBox();
    auto dispatchFunc = makeJsThreadDispatchFunction(
        Ref(std::move(funcContext)),
        [func = std::move(func), interruptible](JavaScriptEntryParameters& jsEntry) {
            auto jsValue = func->getJsValue(jsEntry.jsContext, jsEntry.exceptionTracker);
            if (!jsEntry.exceptionTracker) {
                if (interruptible) {
                    jsEntry.exceptionTracker.clearError();
                }
                return;
            }

            JSFunctionCallContext callContext(jsEntry.jsContext, nullptr, 0, jsEntry.exceptionTracker);
            jsEntry.jsContext.callObjectAsFunction(jsValue, callContext);
        },
        std::move(dispatchAttribution));

    task_id_t taskId = _dispatchQueue->asyncAfter(std::move(dispatchFunc), delayMs);

    // Return a numeric handle that can be used by clearTimeout
    return callContext.getContext().newNumber(static_cast<int32_t>(taskId));
}

JSValueRef JavaScriptRuntime::runtimeUnscheduleWorkItem(JSFunctionNativeCallContext& callContext) {
    auto taskId = callContext.getParameterAsInt(0);
    CHECK_CALL_CONTEXT(callContext);
    _dispatchQueue->cancel(static_cast<int64_t>(taskId));

    return callContext.getContext().newUndefined();
}

JSValueRef JavaScriptRuntime::runtimePushCurrentContext(JSFunctionNativeCallContext& callContext) {
    ContextId contextId = getParameterAsContextId(callContext, 0);
    CHECK_CALL_CONTEXT(callContext);

    Ref<Context> newCurrentContext;
    if (contextId == ContextIdNull) {
        newCurrentContext = _globalContext;
    } else {
        auto result = getContextForId(contextId);
        if (!result) {
            return callContext.throwError(result.moveError());
        }
        newCurrentContext = result.moveValue();
    }

    auto previous = Context::currentRef();
    Context::setCurrent(newCurrentContext);

    _contextsStack.emplace_back(std::move(previous));

    return callContext.getContext().newUndefined();
}

JSValueRef JavaScriptRuntime::runtimePopCurrentContext(JSFunctionNativeCallContext& callContext) {
    if (_contextsStack.empty()) {
        return callContext.throwError(Error("Context stack is empty"));
    }

    auto context = std::move(_contextsStack[_contextsStack.size() - 1]);
    _contextsStack.pop_back();

    Context::setCurrent(std::move(context));

    return callContext.getContext().newUndefined();
}

JSValueRef JavaScriptRuntime::runtimeGetCurrentContext(JSFunctionNativeCallContext& callContext) {
    auto* context = Context::current();
    return callContext.getContext().newNumber(static_cast<int32_t>(context->getContextId()));
}

JSValueRef JavaScriptRuntime::runtimeSaveCurrentContext(JSFunctionNativeCallContext& callContext) {
    // store the current context
    auto context = Context::currentRef();
    _contextsStash.emplace_back(context);
    // and return its id so that it can be used to restore it
    return callContext.getContext().newNumber(static_cast<int32_t>(context->getContextId()));
}

JSValueRef JavaScriptRuntime::runtimeRestoreCurrentContext(JSFunctionNativeCallContext& callContext) {
    ContextId contextId = getParameterAsContextId(callContext, 0);
    CHECK_CALL_CONTEXT(callContext);
    // scan the vector of saved contexts for a matching id
    for (auto i = _contextsStash.begin(); i != _contextsStash.end(); ++i) {
        if ((*i)->getContextId() == contextId) {
            // apply current context
            Context::setCurrent(*i);
            // swap the target context with the context at the end
            // this is safe because we know the vector is not empty
            std::swap(*i, _contextsStash.back());
            // delete the last element from the vector
            _contextsStash.pop_back();
            break;
        }
    };
    return callContext.getContext().newUndefined();
}

JSValueRef JavaScriptRuntime::runtimeDumpMemoryStatistics(JSFunctionNativeCallContext& callContext) {
    auto memoryStatistics = callContext.getContext().dumpMemoryStatistics();
    auto serializedMemoryStatistics =
        Value()
            .setMapValue("memoryUsageBytes", Value(static_cast<double>(memoryStatistics.memoryUsageBytes)))
            .setMapValue("objectsCount", Value(static_cast<double>(memoryStatistics.objectsCount)));

    return valueToJSValue(callContext.getContext(),
                          serializedMemoryStatistics,
                          ReferenceInfoBuilder(),
                          callContext.getExceptionTracker());
}

JSValueRef JavaScriptRuntime::runtimePerformGC(JSFunctionNativeCallContext& callContext) {
    dispatchPerformGcToWorkers();
    performGcNow(callContext.getContext());
    return callContext.getContext().newUndefined();
}

JSValueRef JavaScriptRuntime::runtimeNewWeakRef(JSFunctionNativeCallContext& callContext) {
    // Engine-independent weak reference to a JS object (backs the standard WeakRef global
    // installed by PostInit on engines without native support). Returns an opaque handle.
    return callContext.getContext().newWeakRef(callContext.getParameter(0), callContext.getExceptionTracker());
}

JSValueRef JavaScriptRuntime::runtimeDerefWeakRef(JSFunctionNativeCallContext& callContext) {
    // Returns the referenced object, or undefined once it has been collected.
    return callContext.getContext().derefWeakRef(callContext.getParameter(0), callContext.getExceptionTracker());
}

JSValueRef JavaScriptRuntime::runtimeHeapDump(JSFunctionNativeCallContext& callContext) {
    auto dumpHeapResult = dumpHeap();
    CHECK_CALL_CONTEXT(callContext);
    return callContext.getContext().newArrayBuffer(dumpHeapResult.success() ? dumpHeapResult.value() : BytesView(),
                                                   callContext.getExceptionTracker());
}

static JSValueRef updateErrorHandler(JSFunctionNativeCallContext& callContext, Shared<JSValueRefHolder>& holder) {
    auto callback = callContext.getParameter(0);
    if (callContext.getContext().isValueFunction(callback)) {
        holder = JSValueRefHolder::makeRetainedCallback(
            callContext.getContext(),
            callback,
            ReferenceInfoBuilder(callContext.getReferenceInfo()).withParameter(0),
            callContext.getExceptionTracker());
    } else {
        holder = nullptr;
    }

    return callContext.getContext().newUndefined();
}

enum class ExceptionHandlerResult {
    NOTIFY = 0,
    IGNORE = 1,
    CRASH = 2,
};

/**
 * Call the error handler and return whether the error was fully handled.
 * If the function return false, shouldCrash will be set on whether
 * handling the error at the native level should result in a crash.
 */
static bool notifyErrorHandler(IJavaScriptContext& jsContext,
                               const Shared<JSValueRefHolder>& holder,
                               const Ref<Context>& context,
                               const JSValue& error,
                               bool& shouldCrash) {
    if (holder == nullptr) {
        return false;
    }
    JSExceptionTracker exceptionTracker(jsContext);
    auto jsValue = holder->getJsValue(jsContext, exceptionTracker);
    if (!exceptionTracker) {
        exceptionTracker.clearError();
        return false;
    }

    std::initializer_list<JSValueRef> parameters = {
        JSValueRef::makeRetained(jsContext, error),
        jsContext.newNumber(context != nullptr ? static_cast<int32_t>(context->getContextId()) : 0)};

    JSFunctionCallContext callContext(
        jsContext, parameters.begin(), /* parametersSize */ parameters.size(), exceptionTracker);
    auto result = jsContext.callObjectAsFunction(jsValue, callContext);
    if (!exceptionTracker) {
        exceptionTracker.clearError();
        return false;
    }

    auto handlerResult = static_cast<ExceptionHandlerResult>(jsContext.valueToInt(result.get(), exceptionTracker));
    if (!exceptionTracker) {
        exceptionTracker.clearError();
        return false;
    }

    switch (handlerResult) {
        case ExceptionHandlerResult::NOTIFY:
            return false;
        case ExceptionHandlerResult::IGNORE:
            return true;
        case ExceptionHandlerResult::CRASH:
            shouldCrash = true;
            return false;
    }

    SC_ASSERT_FAIL("Invalid exception handler result");

    return false;
}

JSValueRef JavaScriptRuntime::runtimeSetUncaughtExceptionHandler(JSFunctionNativeCallContext& callContext) {
    return updateErrorHandler(callContext, _uncaughtExceptionHandler);
}

JSValueRef JavaScriptRuntime::runtimeSetUnhandledRejectionHandler(JSFunctionNativeCallContext& callContext) {
    return updateErrorHandler(callContext, _unhandledRejectionHandler);
}

JSValueRef JavaScriptRuntime::runtimeCreateWorker(JSFunctionNativeCallContext& callContext) {
    auto url = callContext.getParameterAsString(0);
    CHECK_CALL_CONTEXT(callContext);
    auto attribution =
        anrDiagnosticsActiveOnJsThread() ? JavaScriptWorker::makeANRAttribution("create", url) : StringBox();
    ScopedNativeCallActivity activity(this, attribution);
    auto workerRuntime = makeShared<JavaScriptRuntime>(_javaScriptBridge,
                                                       _resourceManager,
                                                       _contextManager,
                                                       _mainThreadManager,
                                                       _attributeIds,
                                                       _platformType,
                                                       _enableDebugger,
                                                       ThreadQoSClassHigh,
                                                       _anrDetector,
                                                       _logger,
                                                       true);
    {
        // Workers share the runtime listener so contexts created from a worker (e.g. managed
        // context rendering) can resolve view node trees and submit render requests. Set before
        // postInit so listener-backed runtime tweaks apply during initialization.
        std::lock_guard<Mutex> guard(_listenerMutex);
        workerRuntime->setListener(_listener, _listenerOwner);
    }
    // Workers can create workers of their own; those must be marked when this worker tears down.
    workerRuntime->setStopWorkersOnHostTeardown(_stopWorkersOnHostTeardown);
    workerRuntime->postInit();
    for (const auto& moduleFactory : _moduleFactories) {
        workerRuntime->registerJavaScriptModuleFactory(moduleFactory);
    }
    for (const auto& typeConverter : _typeConverters) {
        workerRuntime->registerTypeConverter(typeConverter.typeName, typeConverter.functionPath);
    }
    auto worker = makeShared<JavaScriptWorker>(strongSmallRef(this), workerRuntime, url);
    worker->postInit();
    CHECK_CALL_CONTEXT(callContext);
    // worker->init(); // call outside of ctor so that shared_from_this() is available
    auto workerJSValue = callContext.getContext().newWrappedObject(worker, callContext.getExceptionTracker());
    CHECK_CALL_CONTEXT(callContext);
    bindRuntimeFunction(callContext.getContext(),
                        callContext.getExceptionTracker(),
                        workerJSValue,
                        "setOnMessage",
                        &JavaScriptRuntime::workerSetOnMessage);
    CHECK_CALL_CONTEXT(callContext);
    bindRuntimeFunction(callContext.getContext(),
                        callContext.getExceptionTracker(),
                        workerJSValue,
                        "postMessage",
                        &JavaScriptRuntime::workerPostMessage);
    CHECK_CALL_CONTEXT(callContext);
    bindRuntimeFunction(callContext.getContext(),
                        callContext.getExceptionTracker(),
                        workerJSValue,
                        "terminate",
                        &JavaScriptRuntime::workerTerminate);
    CHECK_CALL_CONTEXT(callContext);
    {
        std::lock_guard<Mutex> guard(_jsWorkersMutex);
        _jsWorkers.emplace_back(weakRef(workerRuntime.get()));
    }
    // A worker created by a task already running when this runtime was marked joined _jsWorkers too late for
    // markWorkersHostTornDown(). Checked after the append, so either that pass saw it or this sees the flag.
    if (_hostTornDown) {
        workerRuntime->markHostTornDown();
    }
    return workerJSValue;
}

JSValueRef JavaScriptRuntime::queueMicrotask(JSFunctionNativeCallContext& callContext) {
    callContext.getContext().enqueueMicrotask(callContext.getParameter(0), callContext.getExceptionTracker());
    return callContext.getContext().newUndefined();
}

JSValueRef JavaScriptRuntime::performanceNow(JSFunctionNativeCallContext& callContext) {
    return callContext.getContext().newNumber(_upTime.elapsed().milliseconds());
}

template<typename T>
Ref<T> thisFromCallContext(JSFunctionNativeCallContext& callContext) {
    auto val =
        callContext.getContext().valueToWrappedObject(callContext.getThisValue(), callContext.getExceptionTracker());
    return castOrNull<T>(val);
}

// worker.onmessage = func
JSValueRef JavaScriptRuntime::workerSetOnMessage(JSFunctionNativeCallContext& callContext) {
    auto worker = thisFromCallContext<JavaScriptWorker>(callContext);
    if (worker != nullptr) {
        auto callbackValue = callContext.getParameter(0);
        if (!callContext.getContext().isValueFunction(callbackValue)) {
            return callContext.throwError(Error("Expecting Worker onmessage function"));
        }
        auto callback =
            JSValueRefHolder::makeRetainedCallback(callContext.getContext(),
                                                   callbackValue,
                                                   ReferenceInfoBuilder().withProperty(STRING_LITERAL("onmessage")),
                                                   callContext.getExceptionTracker());
        CHECK_CALL_CONTEXT(callContext);
        worker->setHostOnMessage(std::move(callback));
    }
    return callContext.getContext().newUndefined();
}

// worker.postMessage(any, MessagePort[] | undefined)
JSValueRef JavaScriptRuntime::workerPostMessage(JSFunctionNativeCallContext& callContext) {
    auto worker = thisFromCallContext<JavaScriptWorker>(callContext);
    if (worker != nullptr) {
        ScopedNativeCallActivity activity(this,
                                          anrDiagnosticsEnabled() ? worker->getSendANRAttribution() : StringBox());
        auto data = callContext.getParameterAsValue(0);
        CHECK_CALL_CONTEXT(callContext);
        auto transfer = callContext.getParameterSize() > 1 ? callContext.getParameterAsValue(1) : Value::undefined();
        CHECK_CALL_CONTEXT(callContext);
        auto message = JavaScriptMessage::make(data, transfer, nullptr);
        if (!message) {
            return callContext.throwError(message.moveError());
        }
        worker->postMessage(message.moveValue());
    }
    return callContext.getContext().newUndefined();
}

// worker.terminate()
JSValueRef JavaScriptRuntime::workerTerminate(JSFunctionNativeCallContext& callContext) {
    auto worker = thisFromCallContext<JavaScriptWorker>(callContext);
    if (worker != nullptr) {
        worker->terminate();
    }
    return callContext.getContext().newUndefined();
}

constexpr static std::string_view getBuildType() {
    if (snap::kIsDevBuild) {
        return "dev";
    }

    if (snap::kIsGoldBuild) {
        return "gold";
    }

    if (snap::kIsAlphaBuild) {
        return "alpha";
    }

    if (snap::kIsAppstoreBuild) {
        return "prod";
    }

    return "unknown";
}

void JavaScriptRuntime::buildContext(Valdi::IJavaScriptContext& context,
                                     const Ref<ValdiRuntimeTweaks>& tweaks,
                                     JSExceptionTracker& exceptionTracker) {
    VALDI_TRACE("Valdi.configureJsContext");

    context.setListener(this);

    auto globalObject = context.getGlobalObject(exceptionTracker);
    if (!exceptionTracker) {
        return;
    }

    // Expose the global object
    context.setObjectProperty(globalObject.get(), "global", globalObject.get(), exceptionTracker);
    if (!exceptionTracker) {
        return;
    }

    context.setObjectProperty(globalObject.get(), "globalThis", globalObject.get(), exceptionTracker);
    if (!exceptionTracker) {
        return;
    }

    auto runtimeObject = context.newObject(exceptionTracker);
    if (!exceptionTracker) {
        return;
    }

    JS_BIND(context, exceptionTracker, runtimeObject, "postMessage", runtimePostMessage);

    auto jsValdiVersion = context.newNumber(static_cast<int32_t>(valdiVersion));

    context.setObjectProperty(runtimeObject.get(), "version", jsValdiVersion.get(), exceptionTracker);
    if (!exceptionTracker) {
        return;
    }

    auto jsApiVersion = context.newNumber(_resourceManager.getApiVersion());

    context.setObjectProperty(runtimeObject.get(), "apiVersion", jsApiVersion.get(), exceptionTracker);
    if (!exceptionTracker) {
        return;
    }

    auto jsEnableDebugger = context.newBool(_enableDebugger);

    context.setObjectProperty(runtimeObject.get(), "isDebugEnabled", jsEnableDebugger.get(), exceptionTracker);
    if (!exceptionTracker) {
        return;
    }
    auto buildType = context.newStringUTF8(getBuildType(), exceptionTracker);
    if (!exceptionTracker) {
        return;
    }

    context.setObjectProperty(runtimeObject.get(), "buildType", buildType.get(), exceptionTracker);
    if (!exceptionTracker) {
        return;
    }

    // Expose isLoggingEnabled to JS. Disabled in appstore builds, always enabled otherwise.
    bool isLoggingEnabled = !snap::kIsAppstoreBuild;
    auto jsIsLoggingEnabled = context.newBool(isLoggingEnabled);
    context.setObjectProperty(runtimeObject.get(), "isLoggingEnabled", jsIsLoggingEnabled.get(), exceptionTracker);
    if (!exceptionTracker) {
        return;
    }

    // Gate top-down move order behind VALDI_MAX_VIEW_OPERATIONS_PROCESSING_TIME (same as view-op throttling).
    bool useTopDownMoveOrder = tweaks != nullptr && tweaks->useTopDownMoveOrder();
    auto jsUseTopDownMoveOrder = context.newBool(useTopDownMoveOrder);
    context.setObjectProperty(
        runtimeObject.get(), "useTopDownMoveOrder", jsUseTopDownMoveOrder.get(), exceptionTracker);
    if (!exceptionTracker) {
        return;
    }

    std::string_view moduleLoaderTypeStr =
        (tweaks != nullptr && tweaks->enableCommonJsModuleLoader()) ? "commonjs" : "valdi";

    const auto enableModuleUnloadWorklist = tweaks != nullptr && tweaks->enableModuleUnloadWorklist();
    _skipTrailingUnloadGc = tweaks != nullptr && tweaks->skipTrailingUnloadGc();
    auto jsEnableModuleUnloadWorklist = context.newBool(enableModuleUnloadWorklist);
    context.setObjectProperty(
        runtimeObject.get(), "enableModuleUnloadWorklist", jsEnableModuleUnloadWorklist.get(), exceptionTracker);
    if (!exceptionTracker) {
        return;
    }

    auto moduleLoaderType = context.newStringUTF8(moduleLoaderTypeStr, exceptionTracker);
    if (!exceptionTracker) {
        return;
    }

    context.setObjectProperty(runtimeObject.get(), "moduleLoaderType", moduleLoaderType.get(), exceptionTracker);

    if (!exceptionTracker) {
        return;
    }

    JS_BIND(context, exceptionTracker, runtimeObject, "outputLog", runtimeOutputLog);
    JS_BIND(context, exceptionTracker, runtimeObject, "getFrameForElementId", runtimeGetFrameForViewId);
    JS_BIND(context, exceptionTracker, runtimeObject, "getNativeViewForElementId", runtimeGetNativeViewForViewId);
    JS_BIND(context, exceptionTracker, runtimeObject, "takeElementSnapshot", runtimeTakeElementSnapshot);
    JS_BIND(context, exceptionTracker, runtimeObject, "makeOpaque", runtimeMakeOpaque);
    JS_BIND(context, exceptionTracker, runtimeObject, "bytesToString", runtimeBytesToString);
    JS_BIND(context, exceptionTracker, runtimeObject, "configureCallback", runtimeConfigureCallback);
    JS_BIND(context, exceptionTracker, runtimeObject, "makeANRAttributionProxy", runtimeMakeANRAttributionProxy);
    JS_BIND(context, exceptionTracker, runtimeObject, "withCallbackAttribution", runtimeWithCallbackAttribution);
    JS_BIND(context, exceptionTracker, runtimeObject, "getViewNodeDebugInfo", runtimeGetViewNodeDebugInfo);
    JS_BIND(context, exceptionTracker, runtimeObject, "getLayoutDebugInfo", runtimeGetLayoutDebugInfo);
    JS_BIND(context, exceptionTracker, runtimeObject, "getNativeNodeForElementId", runtimeGetNativeNodeForElementId);
    JS_BIND(context, exceptionTracker, runtimeObject, "performSyncWithMainThread", runtimePerformSyncWithMainThread);
    JS_BIND(context, exceptionTracker, runtimeObject, "callOnMainThread", runtimeCallOnMainThread);
    JS_BIND(context, exceptionTracker, runtimeObject, "isModuleLoaded", runtimeIsModuleLoaded);
    JS_BIND(context, exceptionTracker, runtimeObject, "getModuleEntry", runtimeGetModuleEntry);
    JS_BIND(context, exceptionTracker, runtimeObject, "getModuleJsPaths", runtimeGetModuleJsPaths);
    JS_BIND(context, exceptionTracker, runtimeObject, "loadModule", runtimeLoadModule);
    JS_BIND(context, exceptionTracker, runtimeObject, "loadJsModule", runtimeLoadJsModule);
    JS_BIND(context, exceptionTracker, runtimeObject, "getSourceMap", runtimeGetSourceMap);
    JS_BIND(context, exceptionTracker, runtimeObject, "pushCurrentContext", runtimePushCurrentContext);
    JS_BIND(context, exceptionTracker, runtimeObject, "popCurrentContext", runtimePopCurrentContext);
    JS_BIND(context, exceptionTracker, runtimeObject, "getCurrentContext", runtimeGetCurrentContext);
    JS_BIND(context, exceptionTracker, runtimeObject, "saveCurrentContext", runtimeSaveCurrentContext);
    JS_BIND(context, exceptionTracker, runtimeObject, "restoreCurrentContext", runtimeRestoreCurrentContext);
    JS_BIND(context, exceptionTracker, runtimeObject, "getAssets", runtimeGetAssets);
    JS_BIND(context, exceptionTracker, runtimeObject, "makeAssetFromUrl", runtimeMakeAssetFromUrl);
    JS_BIND(context, exceptionTracker, runtimeObject, "makeAssetFromBytes", runtimeMakeAssetFromBytes);
    JS_BIND(context, exceptionTracker, runtimeObject, "addAssetLoadObserver", runtimeAddAssetLoadObserver);

    JS_BIND(context, exceptionTracker, runtimeObject, "makeDirectionalAsset", runtimeMakeDirectionalAsset);
    JS_BIND(context, exceptionTracker, runtimeObject, "makePlatformSpecificAsset", runtimeMakePlatformSpecificAsset);
    JS_BIND(context, exceptionTracker, runtimeObject, "makeThemableAsset", runtimeMakeThemableAsset);
    JS_BIND(context, exceptionTracker, runtimeObject, "getLoadedAssetMetadata", runtimeGetLoadedAssetMetadata);
    JS_BIND(context, exceptionTracker, runtimeObject, "setColorPalette", runtimeSetColorPalette);
    JS_BIND(context, exceptionTracker, runtimeObject, "configureColorPalette", runtimeConfigureColorPalette);
    JS_BIND(context, exceptionTracker, runtimeObject, "setActiveColorPalette", runtimeSetActiveColorPalette);
    JS_BIND(context, exceptionTracker, runtimeObject, "onMainThreadIdle", runtimeOnMainThreadIdle);
    JS_BIND(context, exceptionTracker, runtimeObject, "createWorker", runtimeCreateWorker);

    // Rendering
    JS_BIND(context, exceptionTracker, runtimeObject, "submitRawRenderRequest", runtimeSubmitRenderRequest);

    JS_BIND(context, exceptionTracker, runtimeObject, "getCurrentPlatform", runtimeGetCurrentPlatform);
    JS_BIND(context,
            exceptionTracker,
            runtimeObject,
            "getBackendRenderingTypeForContextId",
            runtimeGetBackendRenderingTypeForContextId);

    JS_BIND(context, exceptionTracker, runtimeObject, "protectNativeRefs", runtimeProtectNativeRefs);

    JS_BIND(context, exceptionTracker, runtimeObject, "getCSSModule", runtimeGetCSSModule);
    JS_BIND(context, exceptionTracker, runtimeObject, "createCSSRule", runtimeCreateCSSRule);

    JS_BIND(context, exceptionTracker, runtimeObject, "internString", runtimeInternString);
    JS_BIND(context, exceptionTracker, runtimeObject, "getAttributeId", runtimeGetAttributeId);

    JS_BIND(context, exceptionTracker, runtimeObject, "createContext", runtimeCreateContext);
    JS_BIND(context, exceptionTracker, runtimeObject, "destroyContext", runtimeDestroyContext);

    JS_BIND(context, exceptionTracker, runtimeObject, "setLayoutSpecs", runtimeSetLayoutSpecs);
    JS_BIND(context, exceptionTracker, runtimeObject, "setViewNodeAssetTracker", runtimeSetViewNodeAssetTracker);
    JS_BIND(context, exceptionTracker, runtimeObject, "measureContext", runtimeMeasureContext);

    // Debugging
    JS_BIND(context, exceptionTracker, runtimeObject, "submitDebugMessage", runtimeSubmitDebugMessage);
    JS_BIND(context, exceptionTracker, runtimeObject, "onUncaughtError", runtimeOnUncaughtError);

    if constexpr (Valdi::kTracingEnabled) {
        JS_BIND(context, exceptionTracker, runtimeObject, "trace", runtimeTrace);
        JS_BIND(context, exceptionTracker, runtimeObject, "makeTraceProxy", runtimeMakeTraceProxy);
    }

    JS_BIND(context, exceptionTracker, runtimeObject, "startTraceRecording", runtimeStartTraceRecording);
    JS_BIND(context, exceptionTracker, runtimeObject, "stopTraceRecording", runtimeStopTraceRecording);
    JS_BIND(
        context, exceptionTracker, runtimeObject, "stopTraceRecordingWithStats", runtimeStopTraceRecordingWithStats);

    JS_BIND(context, exceptionTracker, runtimeObject, "scheduleWorkItem", runtimeScheduleWorkItem);
    JS_BIND(context, exceptionTracker, runtimeObject, "unscheduleWorkItem", runtimeUnscheduleWorkItem);

    JS_BIND(context, exceptionTracker, runtimeObject, "dumpMemoryStatistics", runtimeDumpMemoryStatistics);
    JS_BIND(context, exceptionTracker, runtimeObject, "performGC", runtimePerformGC);
    JS_BIND(context, exceptionTracker, runtimeObject, "newWeakRef", runtimeNewWeakRef);
    JS_BIND(context, exceptionTracker, runtimeObject, "derefWeakRef", runtimeDerefWeakRef);

    JS_BIND(
        context, exceptionTracker, runtimeObject, "setUncaughtExceptionHandler", runtimeSetUncaughtExceptionHandler);
    JS_BIND(
        context, exceptionTracker, runtimeObject, "setUnhandledRejectionHandler", runtimeSetUnhandledRejectionHandler);

    if constexpr (Valdi::shouldEnableJsHeapDump()) {
        JS_BIND(context, exceptionTracker, runtimeObject, "dumpHeap", runtimeHeapDump);
    }

    context.setObjectProperty(globalObject.get(), "runtime", runtimeObject.get(), exceptionTracker);
    if (!exceptionTracker) {
        return;
    }

    auto messagePortClass = JavaScriptMessagePort::makeClass(context, exceptionTracker);
    if (!exceptionTracker) {
        return;
    }
    context.setObjectProperty(globalObject.get(), "MessagePort", messagePortClass.get(), exceptionTracker);
    if (!exceptionTracker) {
        return;
    }
    auto messageChannelClass = JavaScriptMessageChannel::makeClass(context, exceptionTracker);
    if (!exceptionTracker) {
        return;
    }
    context.setObjectProperty(globalObject.get(), "MessageChannel", messageChannelClass.get(), exceptionTracker);
    if (!exceptionTracker) {
        return;
    }

    auto performanceObject = context.newObject(exceptionTracker);
    if (!exceptionTracker) {
        return;
    }
    JS_BIND(context, exceptionTracker, performanceObject, "now", performanceNow);

    auto timeOrigin = getPerformanceTimeOrigin();
    context.setObjectProperty(
        performanceObject.get(), "timeOrigin", context.newNumber(timeOrigin.getTime()).get(), exceptionTracker);
    if (!exceptionTracker) {
        return;
    }

    context.setObjectProperty(globalObject.get(), "performance", performanceObject.get(), exceptionTracker);
    if (!exceptionTracker) {
        return;
    }

    auto processKey = STRING_LITERAL("process");

    auto processObject = makeShared<ValueMap>();
    (*processObject)[STRING_LITERAL("version")] = Value(42);
    (*processObject)[STRING_LITERAL("pid")] = Value(1);
    (*processObject)[STRING_LITERAL("arch")] = Value(STRING_LITERAL("arm64"));
    (*processObject)[STRING_LITERAL("env")] = Value(makeShared<ValueMap>());

    auto processResult =
        valueToJSValue(context, Value(processObject), ReferenceInfoBuilder().withObject(processKey), exceptionTracker);
    if (!exceptionTracker) {
        return;
    }

    JS_BIND(context, exceptionTracker, globalObject, "queueMicrotask", queueMicrotask);

    context.setObjectProperty(runtimeObject.get(), processKey.toStringView(), processResult.get(), exceptionTracker);
    if (!exceptionTracker) {
        return;
    }
}

Result<Void> JavaScriptRuntime::onComponentSetupFailed(const ResourceId& resourceId, const Error& error) {
    return Error(error.rethrow(STRING_FORMAT("Failed to create component {}", resourceId)));
}

Ref<ContextHandler> JavaScriptRuntime::getContextHandler() const {
    return _contextHandler;
}

void JavaScriptRuntime::requestUpdateJsContextHandler(JavaScriptEntryParameters& jsEntry,
                                                      JavaScriptComponentContextHandler& /*handler*/) {
    ensureValdiModuleIsLoaded(jsEntry);
}

std::vector<Ref<JavaScriptRuntime>> JavaScriptRuntime::getAllWorkers() {
    std::lock_guard<Mutex> guard(_jsWorkersMutex);
    std::vector<Ref<JavaScriptRuntime>> out;
    out.reserve(_jsWorkers.size());

    auto it = _jsWorkers.begin();
    while (it != _jsWorkers.end()) {
        auto jsWorker = it->lock();
        if (jsWorker != nullptr && !jsWorker->isDisposed()) {
            out.emplace_back(std::move(jsWorker));
            it++;
        } else {
            it = _jsWorkers.erase(it);
        }
    }

    return out;
}

void JavaScriptRuntime::markWorkersHostTornDown() {
    if (!_stopWorkersOnHostTeardown) {
        return;
    }

    // Not getAllWorkers(): it skips and forgets disposed workers, and a disposed worker can still have work
    // queued that reaches into this runtime's state. Mark outside the lock: dropping the last ref to a worker
    // runs its destructor, which joins its JS thread.
    std::vector<Ref<JavaScriptRuntime>> workers;
    {
        std::lock_guard<Mutex> guard(_jsWorkersMutex);
        workers.reserve(_jsWorkers.size());
        for (const auto& weakWorker : _jsWorkers) {
            auto jsWorker = weakWorker.lock();
            if (jsWorker != nullptr) {
                workers.emplace_back(std::move(jsWorker));
            }
        }
    }
    for (const auto& jsWorker : workers) {
        jsWorker->markHostTornDown();
    }
}

void JavaScriptRuntime::dispatchPerformGcToWorkers() {
    for (const auto& jsWorker : getAllWorkers()) {
        jsWorker->performGc();
    }
}

void JavaScriptRuntime::performGc() {
    constexpr auto reason = JsThreadDispatchReason::PerformGc;
    dispatchOnJsThreadAsync(reason, [=](JavaScriptEntryParameters& entry) {
        dispatchPerformGcToWorkers();
        performGcNow(entry.jsContext);
    });
}

JavaScriptContextMemoryStatistics JavaScriptRuntime::dumpMemoryStatistics() {
    JavaScriptContextMemoryStatistics stats;
    dispatchSynchronouslyOnJsThread(
        JsThreadDispatchReason::DumpMemoryStatistics,
        [=, &stats](JavaScriptEntryParameters& entry) { stats = this->dumpMemoryStatistics(entry.jsContext); });
    return stats;
}

void JavaScriptRuntime::dumpMemoryStatisticsAsync(Function<void(JavaScriptContextMemoryStatistics)> completion) {
    constexpr auto reason = JsThreadDispatchReason::DumpMemoryStatistics;
    dispatchOnJsThreadAsync(reason, [this, completion](JavaScriptEntryParameters& entry) {
        completion(this->dumpMemoryStatistics(entry.jsContext));
    });
}

Shared<JavaScriptModuleContainer> JavaScriptRuntime::getValdiModule(JavaScriptEntryParameters& jsEntry) {
    return importModule(valdiModuleResourceId(), jsEntry);
}

void JavaScriptRuntime::ensureValdiModuleIsLoaded(JavaScriptEntryParameters& jsEntry) {
    getValdiModule(jsEntry);
}

bool JavaScriptRuntime::callComponentFunction(ContextId contextId,
                                              const StringBox& functionName,
                                              const Ref<ValueArray>& additionalParameters) {
    auto context = _contextManager->getContext(contextId);
    if (context == nullptr) {
        return false;
    }

    callComponentFunction(context, functionName, additionalParameters);

    return true;
}

void JavaScriptRuntime::callComponentFunction(const Ref<Context>& context, const StringBox& functionName) {
    callComponentFunction(context, functionName, nullptr);
}

void JavaScriptRuntime::callComponentFunction(const Ref<Context>& context,
                                              const StringBox& functionName,
                                              const Ref<ValueArray>& additionalParameters) {
    _contextHandler->callComponentFunction(context, functionName, additionalParameters);
}

void JavaScriptRuntime::callModuleFunction(const StringBox& module,
                                           const StringBox& functionName,
                                           const Ref<ValueArray>& parameters) {
    constexpr auto reason = JsThreadDispatchReason::CallModuleFunction;
    dispatchOnJsThreadAsync(reason, [this, module, functionName, parameters](auto& jsEntry) {
        auto importResult = this->importModule(module, jsEntry);
        if (!jsEntry.exceptionTracker) {
            return;
        }

        auto moduleJsValue = importResult->getJsValue(jsEntry.jsContext, jsEntry.exceptionTracker);
        if (!jsEntry.exceptionTracker) {
            return;
        }

        if (parameters != nullptr && !parameters->empty()) {
            std::vector<JSValueRef> jsParameters;
            for (const auto& parameter : *parameters) {
                auto jsParameter =
                    valueToJSValue(jsEntry.jsContext, parameter, ReferenceInfoBuilder(), jsEntry.exceptionTracker);
                if (!jsEntry.exceptionTracker) {
                    return;
                }

                jsParameters.emplace_back(jsEntry.jsContext.ensureRetainedValue(std::move(jsParameter)));
            }

            JSFunctionCallContext callContext(
                jsEntry.jsContext, jsParameters.data(), jsParameters.size(), jsEntry.exceptionTracker);
            jsEntry.jsContext.callObjectProperty(moduleJsValue, functionName.toStringView(), callContext);
        } else {
            JSFunctionCallContext callContext(jsEntry.jsContext, nullptr, 0, jsEntry.exceptionTracker);
            jsEntry.jsContext.callObjectProperty(moduleJsValue, functionName.toStringView(), callContext);
        }
    });
}

Error JavaScriptRuntime::onModuleLoadFailed(const Error& error, const ResourceId& resourceId) {
    return error.rethrow(STRING_FORMAT("Failed to load JS module '{}'", resourceId));
}

void JavaScriptRuntime::initializeModuleLoader(JavaScriptEntryParameters& jsEntry) {
    loadJsModule(jsEntry.jsContext, STRING_LITERAL("valdi_core/src/Init"), true, nullptr, 0, jsEntry.exceptionTracker);
    if (!jsEntry.exceptionTracker) {
        return;
    }
    auto globalObjectResult = jsEntry.jsContext.getGlobalObject(jsEntry.exceptionTracker);
    if (!jsEntry.exceptionTracker) {
        return;
    }

    _moduleLoader =
        jsEntry.jsContext.getObjectProperty(globalObjectResult.get(), "moduleLoader", jsEntry.exceptionTracker);
    if (!jsEntry.exceptionTracker) {
        return;
    }
    _moduleLoader = jsEntry.jsContext.ensureRetainedValue(std::move(_moduleLoader));

    auto longObject = jsEntry.jsContext.getObjectProperty(globalObjectResult.get(), "Long", jsEntry.exceptionTracker);
    if (!jsEntry.exceptionTracker) {
        return;
    }

    if (!jsEntry.jsContext.isValueFunction(longObject.get())) {
        jsEntry.exceptionTracker.onError(Error("Failed to resolve Long constructor"));
        return;
    }

    jsEntry.jsContext.setLongConstructor(longObject);
}

Shared<JavaScriptModuleContainer> JavaScriptRuntime::importModule(const StringBox& path,
                                                                  JavaScriptEntryParameters& jsEntry) {
    auto resourceIdResult = JavaScriptPathResolver::resolveResourceId(path);
    if (!resourceIdResult) {
        return nullptr;
    }

    return importModule(resourceIdResult.value(), jsEntry);
}

Shared<JavaScriptModuleContainer> JavaScriptRuntime::importModule(const ResourceId& resourceId,
                                                                  JavaScriptEntryParameters& jsEntry) {
    const auto& it = _modules.find(resourceId);
    if (it != _modules.end()) {
        return it->second;
    }

    auto absoluteModulePath = resourceId.toAbsolutePath();

    VALDI_TRACE_META("Valdi.importModule", absoluteModulePath);
    JavaScriptContextEntry contextEntry(_globalContext);

    auto bundle = _resourceManager.getBundle(resourceId.bundleName);

    auto path = jsEntry.jsContext.newStringUTF8(absoluteModulePath, jsEntry.exceptionTracker);
    if (!jsEntry.exceptionTracker) {
        return nullptr;
    }

    std::initializer_list<JSValueRef> params = {
        std::move(path),
        jsEntry.jsContext.newBool(true), // disableProxy
    };

    JSFunctionCallContext callContext(jsEntry.jsContext, params.begin(), params.size(), jsEntry.exceptionTracker);

    auto result = jsEntry.jsContext.callObjectProperty(
        _moduleLoader.get(), _propertyNameIndex.getJsName(kLoadPropertyName), callContext);
    if (!jsEntry.exceptionTracker) {
        return nullptr;
    }

    auto jsModuleContainer = Valdi::makeShared<JavaScriptModuleContainer>(
        std::move(bundle), jsEntry.jsContext, result.get(), jsEntry.exceptionTracker);
    _modules[resourceId] = jsModuleContainer;

    onModuleLoaded(jsEntry.jsContext, resourceId, result.get(), /* isFromJsEval */ false, jsEntry.exceptionTracker);

    return jsModuleContainer;
}

void JavaScriptRuntime::onModuleLoaded(IJavaScriptContext& jsContext,
                                       const ResourceId& resourceId,
                                       const JSValue& value,
                                       bool isFromJsEval,
                                       JSExceptionTracker& exceptionTracker) {
    if (!exceptionTracker) {
        return;
    }

    if (resourceId == valdiModuleResourceId()) {
        _onDaemonClientEventFunction = exceptionTracker.toRetainedResult(
            jsContext.getObjectProperty(value, "onDaemonClientEvent", exceptionTracker));
        if (!_onDaemonClientEventFunction) {
            onRecoverableError("onModuleLoaded", _onDaemonClientEventFunction.error());
        }

        if (!isFromJsEval) {
            // TODO(simon): We can't stash the JSContextHandler during a jsEval.
            auto makeRootComponentsManagerFunction = exceptionTracker.toResult(
                jsContext.getObjectProperty(value, "makeRootComponentsManager", exceptionTracker));
            if (makeRootComponentsManagerFunction) {
                JSFunctionCallContext callContext(jsContext, nullptr, 0, exceptionTracker);

                auto result =
                    jsContext.callObjectAsFunction(makeRootComponentsManagerFunction.value().get(), callContext);
                if (callContext.getExceptionTracker()) {
                    static auto kRootComponentManagerKey = STRING_LITERAL("RootComponentManager");

                    _contextHandler->setJsContextHandler(makeShared<JSValueRefHolder>(
                        jsContext,
                        result.get(),
                        ReferenceInfoBuilder().withObject(kRootComponentManagerKey).build(),
                        exceptionTracker,
                        false));
                } else {
                    _contextHandler->setJsContextHandler(callContext.getExceptionTracker().extractError());
                }

            } else {
                _contextHandler->setJsContextHandler(makeRootComponentsManagerFunction.error());
            }
        }

        if (!_daemonClients.empty() && _onDaemonClientEventFunction) {
            for (const auto& it : _daemonClients) {
                notifyDaemonClientEvent(jsContext,
                                        DaemonClientEventTypeConnected,
                                        it.second.get(),
                                        JSValue(),
                                        _onDaemonClientEventFunction.value().get(),
                                        exceptionTracker);
            }
        }
    }
}

void JavaScriptRuntime::onModuleUnloaded(const ResourceId& resourceId, JavaScriptEntryParameters& /*jsEntry*/) {
    if (resourceId == valdiModuleResourceId()) {
        _onDaemonClientEventFunction = Result<JSValueRef>();

        _contextHandler->removeJsContextHandler();

        if (_contextHandler->needsJsContextHandler()) {
            _pendingModulesToReload.insert(resourceId);
        }
    } else if (resourceId == symbolicatorResourceId()) {
        _symbolicateFunction = Result<JSValueRef>();
    }
}

void JavaScriptRuntime::unloadAllModules() {
    constexpr auto reason = JsThreadDispatchReason::UnloadAllModules;
    dispatchOnJsThreadAsync(reason, [=](JavaScriptEntryParameters& entry) {
        if (!_modules.empty()) {
            std::vector<ResourceId> resourceIds;
            for (const auto& it : _modules) {
                resourceIds.emplace_back(it.first);
            }

            doUnloadModulesAndDependentModules(resourceIds, false, entry);
        }

        performGcNow(entry.jsContext);
    });
}

void JavaScriptRuntime::unloadUnusedModules(const Ref<AsyncGroup>& completionGroup) {
    completionGroup->enter();

    constexpr auto reason = JsThreadDispatchReason::UnloadUnusedModules;
    dispatchOnJsThreadAsync(reason, [this, completionGroup = completionGroup](JavaScriptEntryParameters& entry) {
        VALDI_TRACE("Valdi.unloadUnusedModules");
        for (const auto& jsWorker : getAllWorkers()) {
            jsWorker->unloadUnusedModules(completionGroup);
        }

        if (_isWorker) {
            // TODO(simon): We cannot yet reliably detect which modules are used within workers,
            // so we just perform a GC instead
            performGcNow(entry.jsContext);
        } else {
            // Unload modules as much as we can, then kick off a GC.
            // Re-do this process until we can't unload a module anymore.
            auto unloaded = true;
            auto didGc = false;
            while (unloaded) {
                unloaded = false;
                while (unloadNextUnusedModule(entry)) {
                    unloaded = true;
                }

                if (!_skipTrailingUnloadGc || unloaded || !didGc) {
                    performGcNow(entry.jsContext);
                    didGc = true;
                }
            }
        }

        completionGroup->leave();
    });
}

void JavaScriptRuntime::unloadUnusedModules(DispatchFunction completion) {
    auto group = makeShared<AsyncGroup>();

    unloadUnusedModules(group);

    group->notify(std::move(completion));
}

FlatSet<ResourceId> JavaScriptRuntime::getAllUsedModules() const {
    FlatSet<ResourceId> allUsedModules;
    for (const auto& context : _contextManager->getAllContexts()) {
        allUsedModules.insert(context->getPath().getResourceId());
    }
    for (const auto& it : _modules) {
        allUsedModules.insert(it.first);
    }
    return allUsedModules;
}

bool JavaScriptRuntime::unloadNextUnusedModule(JavaScriptEntryParameters& entry) {
    auto allUsedModules = getAllUsedModules();

    auto allUsedModulesArray = ValueArray::make(allUsedModules.size());
    size_t i = 0;
    for (const auto& resId : allUsedModules) {
        allUsedModulesArray->emplace(i++, Value(StringCache::getGlobal().makeString(resId.toAbsolutePath())));
    }

    auto allUsedModulesJs =
        valueToJSValue(entry.jsContext, Value(allUsedModulesArray), ReferenceInfoBuilder(), entry.exceptionTracker);
    if (!entry.exceptionTracker) {
        onRecoverableError("unloadNextUnusedModule", entry.exceptionTracker);
        return false;
    }

    JSFunctionCallContext callContext(entry.jsContext, &allUsedModulesJs, 1, entry.exceptionTracker);
    auto result = entry.jsContext.callObjectProperty(
        _moduleLoader.get(), _propertyNameIndex.getJsName(kUnloadAllUnusedPropertyName), callContext);
    if (!entry.exceptionTracker) {
        onRecoverableError("unloadNextUnusedModule", entry.exceptionTracker);
        return false;
    }

    FlatSet<ResourceId> allUnloadedModules;
    onModulesUnloaded(result.get(), allUnloadedModules, entry);

    return !allUnloadedModules.empty();
}

bool JavaScriptRuntime::isInEvalMode() const {
    return !_modulesToAutoReload.empty();
}

void JavaScriptRuntime::reevalUnloadedModulesIfNeeded() {
    constexpr auto reason = JsThreadDispatchReason::ReevalUnloadedModules;
    dispatchOnJsThreadAsync(reason, [=](JavaScriptEntryParameters& entry) {
        auto it = _pendingModulesToReload.begin();
        while (it != _pendingModulesToReload.end()) {
            importModule(*it, entry);
            if (!entry.exceptionTracker) {
                onRecoverableError("reevalModule", entry.exceptionTracker);
            }

            it = _pendingModulesToReload.erase(it);
        }
    });
}

void JavaScriptRuntime::unloadModulesAndDependentModules(const std::vector<ResourceId>& resourceIds,
                                                         bool isHotReloading) {
    constexpr auto reason = JsThreadDispatchReason::UnloadModulesAndDependents;
    dispatchOnJsThreadAsync(reason, [=](JavaScriptEntryParameters& entry) {
        for (const auto& jsWorker : getAllWorkers()) {
            jsWorker->unloadModulesAndDependentModules(resourceIds, isHotReloading);
        }

        doUnloadModulesAndDependentModules(resourceIds, isHotReloading, entry);
        if (isHotReloading) {
            reevalUnloadedModulesIfNeeded();
        }
    });
}

bool JavaScriptRuntime::isJsModuleLoaded(const ResourceId& resourceId) {
    bool loaded = false;

    dispatchSynchronouslyOnJsThread(JsThreadDispatchReason::IsJsModuleLoaded, [&](JavaScriptEntryParameters& entry) {
        auto pathResult = entry.jsContext.newStringUTF8(resourceId.toAbsolutePath(), entry.exceptionTracker);
        if (!entry.exceptionTracker) {
            onRecoverableError("isJsModuleLoaded", entry.exceptionTracker);
            return;
        }

        JSFunctionCallContext params(entry.jsContext, &pathResult, 1, entry.exceptionTracker);
        auto result = entry.jsContext.callObjectProperty(
            _moduleLoader.get(), _propertyNameIndex.getJsName(kIsLoadedPropertyName), params);
        if (!entry.exceptionTracker) {
            onRecoverableError("isJsModuleLoaded", entry.exceptionTracker);
            return;
        }

        auto convertResult =
            jsValueToValue(entry.jsContext, result.get(), ReferenceInfoBuilder(), entry.exceptionTracker);
        if (!entry.exceptionTracker) {
            onRecoverableError("isJsModuleLoaded", entry.exceptionTracker);
            return;
        }

        loaded = convertResult.toBool();
    });

    return loaded;
}

void JavaScriptRuntime::doUnloadModulesAndDependentModules(const std::vector<ResourceId>& resourceIds,
                                                           bool isHotReloading,
                                                           JavaScriptEntryParameters& entry) {
    ValueArrayBuilder paths;
    for (const auto& resourceId : resourceIds) {
        paths.emplace(StringCache::getGlobal().makeString(resourceId.toAbsolutePath()));
    }

    bool disableHotReloaderLazyDenylist = false;
    auto listener = getListener();
    if (isHotReloading && listener) {
        auto runtimeTweaks = listener->getRuntimeTweaks();
        if (runtimeTweaks != nullptr) {
            disableHotReloaderLazyDenylist = runtimeTweaks->disableHotReloaderLazyDenylist();
        }
    }

    auto pathsResult =
        valueToJSValue(entry.jsContext, Value(paths.build()), ReferenceInfoBuilder(), entry.exceptionTracker);

    if (!entry.exceptionTracker) {
        onRecoverableError("unloadModule", entry.exceptionTracker);
        return;
    }

    std::initializer_list<JSValueRef> params = {std::move(pathsResult),
                                                entry.jsContext.newBool(isHotReloading),
                                                entry.jsContext.newBool(disableHotReloaderLazyDenylist)};

    JSFunctionCallContext callContext(entry.jsContext, params.begin(), params.size(), entry.exceptionTracker);

    auto unloadResult = entry.jsContext.callObjectProperty(
        _moduleLoader.get(), _propertyNameIndex.getJsName(kUnloadPropertyName), callContext);

    if (!entry.exceptionTracker) {
        onRecoverableError("unloadModule", entry.exceptionTracker);
        return;
    }

    FlatSet<ResourceId> allRemovedModules;
    allRemovedModules.insert(resourceIds.begin(), resourceIds.end());

    onModulesUnloaded(unloadResult.get(), allRemovedModules, entry);
}

void JavaScriptRuntime::onModulesUnloaded(const JSValue& value,
                                          FlatSet<ResourceId>& allUnloadedModules,
                                          JavaScriptEntryParameters& entry) {
    auto convertResult = jsValueToValue(entry.jsContext, value, ReferenceInfoBuilder(), entry.exceptionTracker);
    if (entry.exceptionTracker) {
        auto result = convertResult.getArrayRef();
        if (result != nullptr) {
            for (const auto& item : *result) {
                auto resourceIdResult = JavaScriptPathResolver::resolveResourceId(item.toStringBox());
                if (!resourceIdResult) {
                    onRecoverableError("onModuleUnloaded", resourceIdResult.error());
                    continue;
                }
                allUnloadedModules.insert(resourceIdResult.moveValue());
            }
        } else {
            onRecoverableError("onModuleUnloaded", Error("Expected array result when calling unload()"));
        }
    } else {
        onRecoverableError("onModuleUnloaded", entry.exceptionTracker);
    }

    for (const auto& resourceId : allUnloadedModules) {
        if (_modulesToAutoReload.contains(resourceId)) {
            _pendingModulesToReload.insert(resourceId);
        }

        auto it = _modules.find(resourceId);
        if (it != _modules.end()) {
            auto moduleContainer = it->second;
            _modules.erase(it);

            onModuleUnloaded(resourceId, entry);
            if (!entry.exceptionTracker) {
                onRecoverableError("onModuleUnloaded", entry.exceptionTracker);
            }

            moduleContainer->didUnload();
        }
    }
}

void JavaScriptRuntime::registerJavaScriptModuleFactory(const Ref<JavaScriptModuleFactory>& moduleFactory) {
    constexpr auto reason = JsThreadDispatchReason::RegisterModuleFactory;
    dispatchOnJsThreadAsync(reason, [=](JavaScriptEntryParameters& entry) {
        _moduleFactories.push_back(moduleFactory);
        auto modulePath = moduleFactory->getModulePath();
        auto pathResult = entry.jsContext.newStringUTF8(modulePath.toStringView(), entry.exceptionTracker);
        if (!entry.exceptionTracker) {
            onRecoverableError("registerJavaScriptModuleFactory", entry.exceptionTracker);
            return;
        }

        auto lambdaFunction = makeShared<JSFunctionWithCallable>(
            ReferenceInfoBuilder().withObject(modulePath), [=](JSFunctionNativeCallContext& callContext) -> JSValueRef {
                JavaScriptContextEntry jsEntry(_globalContext);
                return moduleFactory->loadModule(callContext.getContext(),
                                                 ReferenceInfoBuilder(callContext.getReferenceInfo()),
                                                 callContext.getExceptionTracker());
            });

        auto functionResult = entry.jsContext.newFunction(lambdaFunction, entry.exceptionTracker);
        if (!entry.exceptionTracker) {
            onRecoverableError("registerJavaScriptModuleFactory", entry.exceptionTracker);
            return;
        }

        std::initializer_list<JSValueRef> params = {std::move(pathResult), std::move(functionResult)};

        JSFunctionCallContext callContext(entry.jsContext, params.begin(), params.size(), entry.exceptionTracker);

        entry.jsContext.callObjectProperty(
            _moduleLoader.get(), _propertyNameIndex.getJsName(kRegisterModulePropertyName), callContext);
        if (!entry.exceptionTracker) {
            onRecoverableError("registerJavaScriptModuleFactory", entry.exceptionTracker);
            return;
        }
    });
}

void JavaScriptRuntime::registerTypeConverter(const StringBox& typeName, const StringBox& functionPath) {
    constexpr auto reason = JsThreadDispatchReason::RegisterTypeConverter;
    dispatchOnJsThreadAsync(reason, [=](JavaScriptEntryParameters& jsEntry) {
        auto parsedPath = ComponentPath::parse(functionPath);

        auto importResult = this->importModule(parsedPath.getResourceId(), jsEntry);
        if (!jsEntry.exceptionTracker) {
            return;
        }

        auto jsModule = importResult->getJsValue(jsEntry.jsContext, jsEntry.exceptionTracker);
        if (!jsEntry.exceptionTracker) {
            return;
        }

        JSFunctionCallContext callContext(jsEntry.jsContext, nullptr, 0, jsEntry.exceptionTracker);
        auto converter =
            jsEntry.jsContext.callObjectProperty(jsModule, parsedPath.getSymbolName().toStringView(), callContext);
        if (!jsEntry.exceptionTracker) {
            return;
        }

        auto& typeConverter = _typeConverters.emplace_back();
        typeConverter.typeName = typeName;
        typeConverter.functionPath = functionPath;

        auto* valueMarshaller = jsEntry.jsContext.getValueMarshaller();
        if (valueMarshaller != nullptr) {
            valueMarshaller->registerTypeConverter(typeName, converter, jsEntry.exceptionTracker);
        }
    });
}

MainThreadManager* JavaScriptRuntime::getMainThreadManager() const {
    return &_mainThreadManager;
}

StyleAttributesCache& JavaScriptRuntime::getStyleAttributesCache() {
    if (VALDI_UNLIKELY(_styleAttributesCache == nullptr)) {
        _styleAttributesCache = std::make_unique<StyleAttributesCache>(_attributeIds);
    }
    return *_styleAttributesCache;
}

JSValueRef JavaScriptRuntime::symbolicateError(const JSValueRef& error) {
    if (_javaScriptContext == nullptr || _symbolicating) {
        return error;
    }

    auto& jsContext = *_javaScriptContext;
    _symbolicating = true;

    JSExceptionTracker exceptionTracker(jsContext);
    if (_symbolicateFunction.empty()) {
        JavaScriptEntryParameters jsEntry(jsContext, exceptionTracker, nullptr);
        auto module = exceptionTracker.toResult(importModule(symbolicatorResourceId(), jsEntry));
        if (module) {
            auto jsValue = module.value()->getJsValue(jsContext, exceptionTracker);
            if (exceptionTracker) {
                _symbolicateFunction = exceptionTracker.toRetainedResult(
                    jsContext.getObjectProperty(jsValue, "symbolicate", jsEntry.exceptionTracker));
            } else {
                _symbolicateFunction = exceptionTracker.toResult(JSValueRef::makeUnretained(jsContext, jsValue));
            }
        } else {
            _symbolicateFunction = module.moveError();
        }

        if (!_symbolicateFunction) {
            onRecoverableError("symbolicateError", _symbolicateFunction.error());
        }
    }

    if (_symbolicateFunction.success()) {
        JSFunctionCallContext callContext(jsContext, &error, 1, exceptionTracker);
        auto result = jsContext.callObjectAsFunction(_symbolicateFunction.value().get(), callContext);
        if (!exceptionTracker) {
            onRecoverableError("symbolicateError", exceptionTracker);
        } else {
            _symbolicating = false;
            return result;
        }
    }

    exceptionTracker.clearError();

    _symbolicating = false;
    return error;
}

void JavaScriptRuntime::onUnhandledRejectedPromise(IJavaScriptContext& jsContext, const JSValue& promiseResult) {
    auto currentContext = Context::currentRef();

    bool shouldCrash = false;

    if (notifyErrorHandler(jsContext, _unhandledRejectionHandler, currentContext, promiseResult, shouldCrash)) {
        return;
    }

    JSExceptionTracker exceptionTracker(jsContext);
    auto value = jsValueToValue(jsContext, promiseResult, ReferenceInfoBuilder(), exceptionTracker);
    exceptionTracker.clearError();

    if (value.isError()) {
        handleUncaughtJsErrorNoHandler(currentContext, value.getError(), /* isUnhandledPromise */ true, shouldCrash);
    } else {
        handleUncaughtJsErrorNoHandler(
            currentContext, Error(value.toStringBox()), /* isUnhandledPromise */ true, shouldCrash);
    }
}

Ref<JSStackTraceProvider> JavaScriptRuntime::captureCurrentStackTrace() {
    if (_javaScriptContext == nullptr) {
        return nullptr;
    }

    // Debugger and force flags always enable stack trace capture
    bool shouldCapture = _forceStackTraceCapture || _enableDebugger;

    auto listener = getListener();
    if (!shouldCapture && listener && isInJsThread()) {
        auto currentContext = Context::currentRef();
        if (currentContext != nullptr && !currentContext->getScopeName().isEmpty()) {
            auto runtimeTweaks = listener->getRuntimeTweaks();
            shouldCapture = runtimeTweaks != nullptr && runtimeTweaks->enableScopedContextStackTraceCapture();
        }
    }

    if (!shouldCapture) {
        return nullptr;
    }

    return doCaptureCurrentStackTrace(*_javaScriptContext);
}

void JavaScriptRuntime::setForceStackTraceCapture(bool force) {
    _forceStackTraceCapture = force;
}

Ref<JSStackTraceProvider> JavaScriptRuntime::doCaptureCurrentStackTrace(IJavaScriptContext& jsContext) {
    JSExceptionTracker exceptionTracker(jsContext);
    auto error = _javaScriptContext->newError("", std::nullopt, exceptionTracker);
    if (!exceptionTracker) {
        exceptionTracker.clearError();
        return nullptr;
    }

    JavaScriptContextEntry entry(_globalContext);

    return makeShared<JavaScriptErrorStackTrace>(jsContext, error.get(), exceptionTracker);
}

void JavaScriptRuntime::performGcNow(IJavaScriptContext& jsContext) {
    VALDI_TRACE("Valdi.performGcNow");
    _hasGcScheduled = false;
    jsContext.garbageCollect();
    VALDI_DEBUG(*_logger, "Performed JS GC");
}

JavaScriptContextMemoryStatistics JavaScriptRuntime::dumpMemoryStatistics(IJavaScriptContext& jsContext) {
    return jsContext.dumpMemoryStatistics();
}

Result<Value> JavaScriptRuntime::evaluateScript(const BytesView& script, const StringBox& sourceFilename) {
    Result<Value> result;
    dispatchSynchronouslyOnJsThread(JsThreadDispatchReason::EvaluateScript, [&](JavaScriptEntryParameters& jsEntry) {
        auto loadResult =
            loadJsModuleFromBytes(jsEntry.jsContext, script, sourceFilename, nullptr, 0, jsEntry.exceptionTracker);

        if (!jsEntry.exceptionTracker) {
            result = jsEntry.exceptionTracker.extractError();
            return;
        }

        auto convertedValue =
            jsValueToValue(jsEntry.jsContext, loadResult.first.get(), ReferenceInfoBuilder(), jsEntry.exceptionTracker);

        if (!jsEntry.exceptionTracker) {
            result = jsEntry.exceptionTracker.extractError();
            return;
        }

        result = convertedValue;
    });

    return result;
}

Result<Void> JavaScriptRuntime::evalModuleSync(const StringBox& path, bool reevalOnReload) {
    auto resourceIdResult = JavaScriptPathResolver::resolveResourceId(path);
    if (!resourceIdResult) {
        return resourceIdResult.moveError();
    }

    Result<Void> result = Void();

    dispatchSynchronouslyOnJsThread(JsThreadDispatchReason::EvalModuleSync, [&](JavaScriptEntryParameters& jsEntry) {
        if (reevalOnReload) {
            _modulesToAutoReload.insert(resourceIdResult.value());
        }

        auto importResult = this->importModule(resourceIdResult.value(), jsEntry);
        if (!jsEntry.exceptionTracker) {
            if (reevalOnReload) {
                onRecoverableError("evalModuleSync", jsEntry.exceptionTracker);
            } else {
                result = jsEntry.exceptionTracker.extractError();
            }
        }
    });

    return result;
}

int32_t JavaScriptRuntime::pushModuleToMarshaller(
    const std::shared_ptr<snap::valdi_core::JSRuntimeNativeObjectsManager>& nativeObjectsManager,
    const Valdi::StringBox& path,
    int64_t marshallerHandle) {
    auto marshaller = reinterpret_cast<Marshaller*>(marshallerHandle);
    return pushModuleToMarshaller(nativeObjectsManager, path, *marshaller);
}

int32_t JavaScriptRuntime::pushModuleToMarshaller(
    const /*not-null*/ std::shared_ptr<snap::valdi_core::JSRuntimeNativeObjectsManager>& nativeObjectsManager,
    const Valdi::StringBox& path,
    Marshaller& marshaller) {
    int32_t retValue = 0;
    bool taskRan = false;
    // Callers resolving from off the JS thread have no parent label to inherit, so the module path is
    // the only thing that points the dispatch at an owner.
    auto attribution = anrDiagnosticsEnabled() ?
                           STRING_FORMAT("runtime.pushModuleToMarshaller({})", path.toStringView()) :
                           StringBox();
    dispatchOnJsThreadSync(attribution, [&](JavaScriptEntryParameters& jsEntry) {
        taskRan = true;
        auto importResult = this->importModule(path, jsEntry);
        if (!jsEntry.exceptionTracker) {
            marshaller.getExceptionTracker().onError(jsEntry.exceptionTracker.extractError());
            return;
        }

        if (nativeObjectsManager != nullptr) {
            auto* impl = dynamic_cast<JSRuntimeNativeObjectsManagerImpl*>(nativeObjectsManager.get());
            auto context = impl->getContext();
            if (context == nullptr) {
                if constexpr (snap::kIsGoldBuild || snap::kIsDevBuild) {
                    marshaller.getExceptionTracker().onError("Associated JSRuntimeNativeObjectsManager was disposed");
                    return;
                } else {
                    // Fallback on global context on prod builds to avoid crashes.
                    context = _globalContext;
                }
            }

            ContextEntry subEntry(context);
            retValue = importResult->pushToMarshaller(jsEntry.jsContext, marshaller);
        } else {
            retValue = importResult->pushToMarshaller(jsEntry.jsContext, marshaller);
        }
    });

    if (!taskRan) {
        // JS-thread tasks are dropped once the runtime is disposed/torn down (e.g. logout). Report
        // that as a module-resolution error instead of leaving the slot empty: an empty slot
        // unmarshals as 'undefined' and surfaces as a misleading conversion failure at the call
        // site.
        //
        // The distinguishable teardown code lets a marshalling boundary degrade gracefully rather
        // than raise. The kill switch omits the code (reverting to the plain raising behavior) so the
        // degrade can be disabled remotely without a rebuild. It reads _resolutionTeardownDegradeEnabled,
        // which Runtime::setRuntimeTweaks keeps in sync with the host-backed tweak — the listener is
        // already detached by the time this branch runs, so it can't be read through it here.
        int32_t errorCode = _resolutionTeardownDegradeEnabled ? kResolutionSkippedDuringTeardownErrorCode : 0;
        marshaller.getExceptionTracker().onError(
            Error(STRING_FORMAT("Cannot load module '{}': the JS runtime has been destroyed", path), errorCode));
    }

    return retValue;
}

void JavaScriptRuntime::addModuleUnloadObserver(const Valdi::StringBox& path, const Valdi::Value& observer) {
    constexpr auto reason = JsThreadDispatchReason::AddModuleUnloadObserver;
    dispatchOnJsThreadAsync(reason, [this, path, observer](JavaScriptEntryParameters& jsEntry) {
        auto importResult = this->importModule(path, jsEntry);
        if (!jsEntry.exceptionTracker) {
            onRecoverableError("getModule", jsEntry.exceptionTracker);
            return;
        }

        importResult->addUnloadObserver(observer);
    });
}

void JavaScriptRuntime::preloadModule(const StringBox& path, int32_t maxDepth) {
    constexpr auto reason = JsThreadDispatchReason::PreloadModule;
    dispatchOnJsThreadAsync(reason, [=](JavaScriptEntryParameters& jsEntry) {
        VALDI_TRACE_META("Valdi.preloadModule", path);

        std::initializer_list<JSValueRef> params = {
            jsEntry.jsContext.newStringUTF8(path.toStringView(), jsEntry.exceptionTracker),
            jsEntry.jsContext.newNumber(maxDepth)};

        if (!jsEntry.exceptionTracker) {
            return;
        }

        JSFunctionCallContext callContext(jsEntry.jsContext, params.begin(), params.size(), jsEntry.exceptionTracker);

        jsEntry.jsContext.callObjectProperty(
            _moduleLoader.get(), _propertyNameIndex.getJsName(kPreloadModulePropertyName), callContext);
    });
}

void JavaScriptRuntime::preloadModules(const std::vector<StringBox>& paths, int32_t maxDepth) {
    _resourceManager.warmUpBundles(paths);

    // Read the yield chunk size live (not an init-time snapshot) so a tweak ramp takes effect on the
    // next capture without an app restart, and so it is unaffected by runtime-init vs
    // config-availability ordering. 0 = evaluate the batch as a single uninterrupted task (default).
    int32_t chunkSize = 0;
    if (auto listener = getListener()) {
        auto runtimeTweaks = listener->getRuntimeTweaks();
        if (runtimeTweaks != nullptr) {
            chunkSize = runtimeTweaks->preloadYieldChunkSize();
        }
    }

    constexpr auto reason = JsThreadDispatchReason::PreloadModules;
    dispatchOnJsThreadAsync(reason, [=](JavaScriptEntryParameters& jsEntry) {
        VALDI_TRACE("Valdi.preloadModules");

        auto pathsArray =
            jsEntry.jsContext.newArrayWithValues(paths.size(), jsEntry.exceptionTracker, [&](size_t i) -> JSValueRef {
                return jsEntry.jsContext.newStringUTF8(paths[i].toStringView(), jsEntry.exceptionTracker);
            });

        if (!jsEntry.exceptionTracker) {
            return;
        }

        // Third arg (chunkSize) is optional in ModuleLoader.preloadBatch; 0 preserves the original
        // single-task evaluation. > 0 makes it yield between chunks so the watchdog ack can run.
        std::initializer_list<JSValueRef> params = {
            pathsArray, jsEntry.jsContext.newNumber(maxDepth), jsEntry.jsContext.newNumber(chunkSize)};

        JSFunctionCallContext callContext(jsEntry.jsContext, params.begin(), params.size(), jsEntry.exceptionTracker);

        jsEntry.jsContext.callObjectProperty(
            _moduleLoader.get(), _propertyNameIndex.getJsName(kPreloadBatchPropertyName), callContext);
    });
}

void JavaScriptRuntime::warmUpValueMarshaller(const Value& value) {
    constexpr auto reason = JsThreadDispatchReason::WarmUpValueMarshaller;
    dispatchOnJsThreadAsync(reason, [value](JavaScriptEntryParameters& jsEntry) {
        VALDI_TRACE("Valdi.warmUpValueMarshaller");
        valueToJSValue(jsEntry.jsContext, value, ReferenceInfoBuilder(), jsEntry.exceptionTracker);
    });
}

std::shared_ptr<snap::valdi_core::JSRuntimeNativeObjectsManager> JavaScriptRuntime::createNativeObjectsManager(
    const std::string& scopeName) {
    auto scopeNameBox = scopeName.empty() ? StringBox() : StringCache::getGlobal().makeString(scopeName);
    auto context = _contextManager->createContext(nullptr, nullptr, /* deferRender */ true, scopeNameBox);

    return makeShared<JSRuntimeNativeObjectsManagerImpl>(*_contextManager, std::move(context));
}

void JavaScriptRuntime::destroyNativeObjectsManager(
    const std::shared_ptr<snap::valdi_core::JSRuntimeNativeObjectsManager>& nativeObjectsManager) {
    auto* impl = dynamic_cast<JSRuntimeNativeObjectsManagerImpl*>(nativeObjectsManager.get());
    dispatchOnJsThread(
        impl->getContext(), JavaScriptTaskScheduleTypeDefault, 0, [nativeObjectsManager](auto& /*jsEntry*/) {
            auto* impl = dynamic_cast<JSRuntimeNativeObjectsManagerImpl*>(nativeObjectsManager.get());
            impl->doDispose();
        });
}

std::shared_ptr<snap::valdi_core::JSRuntime> JavaScriptRuntime::createWorker() {
    auto workerRuntime = makeShared<JavaScriptRuntime>(_javaScriptBridge,
                                                       _resourceManager,
                                                       _contextManager,
                                                       _mainThreadManager,
                                                       _attributeIds,
                                                       _platformType,
                                                       _enableDebugger,
                                                       ThreadQoSClassHigh,
                                                       _anrDetector,
                                                       _logger,
                                                       true);
    {
        // Workers share the runtime listener so contexts created from a worker (e.g. managed
        // context rendering) can resolve view node trees and submit render requests. Set before
        // postInit so listener-backed runtime tweaks apply during initialization.
        std::lock_guard<Mutex> guard(_listenerMutex);
        workerRuntime->setListener(_listener, _listenerOwner);
    }
    // Workers can create workers of their own; those must be marked when this worker tears down.
    workerRuntime->setStopWorkersOnHostTeardown(_stopWorkersOnHostTeardown);
    workerRuntime->postInit();
    for (const auto& moduleFactory : _moduleFactories) {
        workerRuntime->registerJavaScriptModuleFactory(moduleFactory);
    }
    for (const auto& typeConverter : _typeConverters) {
        workerRuntime->registerTypeConverter(typeConverter.typeName, typeConverter.functionPath);
    }
    {
        std::lock_guard<Mutex> guard(_jsWorkersMutex);
        _jsWorkers.emplace_back(weakRef(workerRuntime.get()));
    }
    // A worker created by a task already running when this runtime was marked joined _jsWorkers too late for
    // markWorkersHostTornDown(). Checked after the append, so either that pass saw it or this sees the flag.
    if (_hostTornDown) {
        workerRuntime->markHostTornDown();
    }
    return std::dynamic_pointer_cast<snap::valdi_core::JSRuntime>(*workerRuntime->getInnerSharedPtr());
}

void JavaScriptRuntime::runOnJsThread(const Value& runnable) {
    dispatchOnJsThreadAsync(STRING_LITERAL("runtime.runOnJsThread"), [=](JavaScriptEntryParameters& entry) {
        auto* func = runnable.getFunction();
        if (func != nullptr) {
            (*func)();
        }
    });
}

void JavaScriptRuntime::runOnJsThreadWithAttribution(const std::string& attribution, const Value& runnable) {
    auto dispatchAttribution = anrDiagnosticsEnabled() ? StringCache::getGlobal().makeString(attribution) : StringBox();
    dispatchOnJsThreadAsync(dispatchAttribution, [=](JavaScriptEntryParameters& entry) {
        auto* func = runnable.getFunction();
        if (func != nullptr) {
            (*func)();
        }
    });
}

void JavaScriptRuntime::daemonClientConnected(const Shared<IDaemonClient>& daemonClient) {
    constexpr auto reason = JsThreadDispatchReason::DaemonClientConnected;
    dispatchOnJsThreadAsync(reason, [=](JavaScriptEntryParameters& jsEntry) {
        Value wrappedDaemonClient;

        wrappedDaemonClient.setMapValue("connectionId", Value(daemonClient->getConnectionId()));
        wrappedDaemonClient.setMapValue(
            "submitRequest",
            Value(makeShared<ValueFunctionWithCallable>([=](const ValueFunctionCallContext& callContext) -> Value {
                auto payload = callContext.getParameter(0);

                auto callback = callContext.getParameterAsFunction(1);
                if (!callContext.getExceptionTracker()) {
                    return Value::undefined();
                }

                daemonClient->submitRequest(payload, callback);

                return Value::undefined();
            })));

        static auto kDaemonClientKey = STRING_LITERAL("DaemonClient");

        auto daemonClientJs = valueToJSValue(jsEntry.jsContext,
                                             wrappedDaemonClient,
                                             ReferenceInfoBuilder().withObject(kDaemonClientKey),
                                             jsEntry.exceptionTracker);
        if (!jsEntry.exceptionTracker) {
            onRecoverableError("daemonClientConnected", jsEntry.exceptionTracker);
            return;
        }

        _daemonClients[daemonClient->getConnectionId()] =
            JSValueRef::makeRetained(jsEntry.jsContext, daemonClientJs.get());

        auto jsDebuggerInfo = jsEntry.jsContext.getDebuggerInfo();
        if (jsDebuggerInfo.has_value()) {
            daemonClient->sendJsDebuggerInfo(jsDebuggerInfo.value().debuggerPort,
                                             jsDebuggerInfo.value().websocketTargets);
        }

        notifyDaemonClientEvent(DaemonClientEventTypeConnected, daemonClientJs.get(), JSValue(), jsEntry);
        if (!jsEntry.exceptionTracker) {
            onRecoverableError("daemonClientConnected", jsEntry.exceptionTracker);
            return;
        }
    });
}

void JavaScriptRuntime::daemonClientDisconnected(const Shared<IDaemonClient>& daemonClient) {
    constexpr auto reason = JsThreadDispatchReason::DaemonClientDisconnected;
    dispatchOnJsThreadAsync(reason, [=](JavaScriptEntryParameters& jsEntry) {
        const auto& it = _daemonClients.find(daemonClient->getConnectionId());
        if (it != _daemonClients.end()) {
            auto daemonClientJs = it->second;
            _daemonClients.erase(it);

            notifyDaemonClientEvent(DaemonClientEventTypeDisconnected, daemonClientJs.get(), JSValue(), jsEntry);
            if (!jsEntry.exceptionTracker) {
                onRecoverableError("daemonClientDisconnected", jsEntry.exceptionTracker);
                return;
            }
        }
    });
}

void JavaScriptRuntime::daemonClientDidReceiveClientPayload(const Shared<IDaemonClient>& daemonClient,
                                                            int senderClientId,
                                                            const BytesView& payload) {
    constexpr auto reason = JsThreadDispatchReason::DaemonClientPayload;
    dispatchOnJsThreadAsync(reason, [=](JavaScriptEntryParameters& entry) {
        const auto& it = _daemonClients.find(daemonClient->getConnectionId());
        if (it != _daemonClients.end()) {
            auto payloadString = entry.jsContext.newStringUTF8(payload.asStringView(), entry.exceptionTracker);
            if (!entry.exceptionTracker) {
                onRecoverableError("daemonClientDidReceiveClientPayload", entry.exceptionTracker);
                return;
            }

            auto payloadObject = entry.jsContext.newObject(entry.exceptionTracker);
            if (!entry.exceptionTracker) {
                onRecoverableError("daemonClientDidReceiveClientPayload", entry.exceptionTracker);
                return;
            }

            entry.jsContext.setObjectProperty(
                payloadObject.get(), "payload", payloadString.get(), entry.exceptionTracker);
            if (!entry.exceptionTracker) {
                onRecoverableError("daemonClientDidReceiveClientPayload", entry.exceptionTracker);
                return;
            }

            auto jsSenderClientId = entry.jsContext.newNumber(senderClientId);
            entry.jsContext.setObjectProperty(
                payloadObject.get(), "senderClientId", jsSenderClientId.get(), entry.exceptionTracker);
            if (!entry.exceptionTracker) {
                onRecoverableError("daemonClientDidReceiveClientPayload", entry.exceptionTracker);
                return;
            }

            notifyDaemonClientEvent(
                DaemonClientEventTypeReceivedClientPayload, it->second.get(), payloadObject.get(), entry);
        }
    });
}

void JavaScriptRuntime::notifyDaemonClientEvent(DaemonClientEventType eventType,
                                                const JSValue& daemonClient,
                                                const JSValue& payload,
                                                JavaScriptEntryParameters& jsEntry) {
    ensureValdiModuleIsLoaded(jsEntry);
    if (!jsEntry.exceptionTracker) {
        onRecoverableError("notifyDaemonClientEvent", jsEntry.exceptionTracker);
        return;
    }

    if (_onDaemonClientEventFunction) {
        notifyDaemonClientEvent(jsEntry.jsContext,
                                eventType,
                                daemonClient,
                                payload,
                                _onDaemonClientEventFunction.value().get(),
                                jsEntry.exceptionTracker);
    }
}

void JavaScriptRuntime::notifyDaemonClientEvent(IJavaScriptContext& jsContext,
                                                DaemonClientEventType eventType,
                                                const JSValue& daemonClient,
                                                const JSValue& payload,
                                                const JSValue& onDaemonClientEventFunction,
                                                JSExceptionTracker& exceptionTracker) {
    std::initializer_list<JSValueRef> params = {
        jsContext.newNumber(static_cast<int32_t>(eventType)),
        JSValueRef::makeUnretained(jsContext, daemonClient),
        JSValueRef::makeUnretained(jsContext, payload),
    };

    JSFunctionCallContext callContext(jsContext, params.begin(), params.size(), exceptionTracker);

    jsContext.callObjectAsFunction(onDaemonClientEventFunction, callContext);
    if (!exceptionTracker) {
        onRecoverableError("notifyDaemonClientEvent", exceptionTracker);
    }
}

void JavaScriptRuntime::setDefaultViewManagerContext(const Ref<ViewManagerContext>& viewManagerContext) {
    constexpr auto reason = JsThreadDispatchReason::SetDefaultViewManagerContext;
    dispatchOnJsThreadAsync(reason, [=](auto& /*entry*/) { _defaultViewManagerContext = viewManagerContext; });
}

std::future<Result<DumpedLogs>> JavaScriptRuntime::dumpLogs(bool includeMetadata, bool includeVerbose) {
    auto promise = Valdi::makeShared<std::promise<Result<DumpedLogs>>>();
    auto future = promise->get_future();

    constexpr auto reason = JsThreadDispatchReason::DumpLogs;
    JavaScriptThreadTask task = [promise, this, includeMetadata, includeVerbose](JavaScriptEntryParameters& jsEntry) {
        auto bugReportModule = importModule(STRING_LITERAL("valdi_core/src/BugReporter"), jsEntry);
        if (!jsEntry.exceptionTracker) {
            promise->set_value(jsEntry.exceptionTracker.extractError());
            return;
        }

        auto jsValue = bugReportModule->getJsValue(jsEntry.jsContext, jsEntry.exceptionTracker);
        if (!jsEntry.exceptionTracker) {
            promise->set_value(jsEntry.exceptionTracker.extractError());
            return;
        }

        auto dumpLogMetadataFunction =
            jsEntry.jsContext.getObjectProperty(jsValue, "dumpLogMetadata", jsEntry.exceptionTracker);
        if (!jsEntry.exceptionTracker) {
            promise->set_value(jsEntry.exceptionTracker.extractError());
            return;
        }

        std::initializer_list<JSValueRef> params = {
            jsEntry.jsContext.newBool(includeMetadata),
            jsEntry.jsContext.newBool(includeVerbose),
        };

        JSFunctionCallContext callContext(jsEntry.jsContext, params.begin(), params.size(), jsEntry.exceptionTracker);

        auto dumpResult = jsEntry.jsContext.callObjectAsFunction(dumpLogMetadataFunction.get(), callContext);
        if (!jsEntry.exceptionTracker) {
            promise->set_value(jsEntry.exceptionTracker.extractError());
            return;
        }

        auto valueResult =
            jsValueToValue(jsEntry.jsContext, dumpResult.get(), ReferenceInfoBuilder(), jsEntry.exceptionTracker);
        if (!jsEntry.exceptionTracker) {
            promise->set_value(jsEntry.exceptionTracker.extractError());
            return;
        }

        const auto* array = valueResult.getArray();
        if (array == nullptr || array->size() % 3 != 0) {
            promise->set_value(Value::invalidTypeError(ValueType::Array, valueResult.getType()));
            return;
        }

        DumpedLogs logs;

        size_t i = 0;
        while (i < array->size()) {
            auto name = (*array)[i++];
            auto verbose = (*array)[i++];
            auto metadata = (*array)[i++];

            if (name.isString() && !verbose.isNullOrUndefined()) {
                logs.appendVerbose(name.toStringBox().prepend("[JS] "), verbose);
            }
            if (metadata.isMap()) {
                for (const auto& it : *metadata.getMap()) {
                    logs.appendMetadata(it.first, it.second.toStringBox());
                }
            }
        }
        promise->set_value(std::move(logs));
    };
    dispatchOnJsThreadAsync(reason, std::move(task));

    return future;
}

std::vector<JavaScriptCapturedStacktrace> JavaScriptRuntime::captureStackTraces(
    std::chrono::steady_clock::duration timeout) {
    auto session = makeShared<JavaScriptStacktraceCaptureSession>();
    Ref<IJavaScriptContext> jsContext;

    {
        std::lock_guard<Mutex> lock(_mutex);
        jsContext = _javaScriptContext;

        if (jsContext == nullptr) {
            return {};
        }

        _stacktraceCaptureSessions.emplace_back(session);
        jsContext->requestInterrupt();
    }

    if (_dispatchQueue->isCurrent()) {
        onInterrupt(*jsContext);
    } else {
        _dispatchQueue->async([session]() {
            // If our dispatch queue evaluated our call, we mark the current capture as completed
            // because it would mean that we finished executing tasks that were in the JS thread before.
            session->setCapturedStacktrace(
                JavaScriptCapturedStacktrace(JavaScriptCapturedStacktrace::Status::NOT_RUNNING, StringBox(), nullptr));
        });
    }

    snap::utils::time::StopWatch sw;
    sw.start();

    while (!session->finishedCapture()) {
        if (sw.elapsed().chrono() > timeout) {
            session->setCapturedStacktrace(
                JavaScriptCapturedStacktrace(JavaScriptCapturedStacktrace::Status::TIMED_OUT, StringBox(), nullptr));
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
    }

    auto capturedStacktrace = session->getCapturedStacktrace();
    if (!capturedStacktrace) {
        return {};
    }

    return {capturedStacktrace.value()};
}

void JavaScriptRuntime::onInterrupt(IJavaScriptContext& jsContext) {
    for (;;) {
        Ref<JavaScriptStacktraceCaptureSession> captureSession;

        {
            std::lock_guard<Mutex> lock(_mutex);
            if (_stacktraceCaptureSessions.empty()) {
                return;
            }
            captureSession = _stacktraceCaptureSessions.back();
            _stacktraceCaptureSessions.pop_back();
        }

        auto stacktrace = doCaptureCurrentStackTrace(jsContext);
        auto stackTraceString = stacktrace->getStackTrace();
        // The bundle named by the stack only feeds ANR reporting, so it rides the same gate as the breadcrumbs.
        auto stackBundleName = anrDiagnosticsEnabled() ? stacktrace->getStackBundleName() : StringBox();
        captureSession->setCapturedStacktrace(JavaScriptCapturedStacktrace(
            JavaScriptCapturedStacktrace::Status::RUNNING, stackTraceString, Context::currentRef(), stackBundleName));
    }
}

void JavaScriptRuntime::lockNextWorker(std::vector<IJavaScriptContext*>& jsContexts,
                                       std::vector<Ref<JavaScriptRuntime>>& jsWorkers,
                                       const DispatchFunction& onDone) {
    if (jsWorkers.empty()) {
        onDone();
        return;
    }

    auto jsWorker = jsWorkers.front();
    jsWorkers.erase(jsWorkers.begin());

    jsWorker->lockAllJSContexts(jsContexts, [&]() { lockNextWorker(jsContexts, jsWorkers, onDone); });
}

void JavaScriptRuntime::lockAllJSContexts(std::vector<IJavaScriptContext*>& jsContexts,
                                          const DispatchFunction& onDone) {
    dispatchSynchronouslyOnJsThread(JsThreadDispatchReason::LockAllJSContexts, [&](JavaScriptEntryParameters& jsEntry) {
        jsContexts.emplace_back(&jsEntry.jsContext);

        auto jsWorkers = getAllWorkers();

        lockNextWorker(jsContexts, jsWorkers, onDone);
    });
}

static StringBox dispatchReasonName(JsThreadDispatchReason reason) {
    switch (reason) {
        case JsThreadDispatchReason::SetValueToGlobalObject:
            return STRING_LITERAL("runtime.setValueToGlobalObject");
        case JsThreadDispatchReason::PerformGc:
            return STRING_LITERAL("runtime.performGc");
        case JsThreadDispatchReason::DumpMemoryStatistics:
            return STRING_LITERAL("runtime.dumpMemoryStatistics");
        case JsThreadDispatchReason::UnloadAllModules:
            return STRING_LITERAL("runtime.unloadAllModules");
        case JsThreadDispatchReason::UnloadUnusedModules:
            return STRING_LITERAL("runtime.unloadUnusedModules");
        case JsThreadDispatchReason::ReevalUnloadedModules:
            return STRING_LITERAL("runtime.reevalUnloadedModulesIfNeeded");
        case JsThreadDispatchReason::UnloadModulesAndDependents:
            return STRING_LITERAL("runtime.unloadModulesAndDependentModules");
        case JsThreadDispatchReason::IsJsModuleLoaded:
            return STRING_LITERAL("runtime.isJsModuleLoaded");
        case JsThreadDispatchReason::EvaluateScript:
            return STRING_LITERAL("runtime.evaluateScript");
        case JsThreadDispatchReason::EvalModuleSync:
            return STRING_LITERAL("runtime.evalModuleSync");
        case JsThreadDispatchReason::RegisterModuleFactory:
            return STRING_LITERAL("runtime.registerJavaScriptModuleFactory");
        case JsThreadDispatchReason::RegisterTypeConverter:
            return STRING_LITERAL("runtime.registerTypeConverter");
        case JsThreadDispatchReason::CallModuleFunction:
            return STRING_LITERAL("runtime.callModuleFunction");
        case JsThreadDispatchReason::AddModuleUnloadObserver:
            return STRING_LITERAL("runtime.addModuleUnloadObserver");
        case JsThreadDispatchReason::PreloadModule:
            return STRING_LITERAL("runtime.preloadModule");
        case JsThreadDispatchReason::PreloadModules:
            return STRING_LITERAL("runtime.preloadModules");
        case JsThreadDispatchReason::ScheduleWorkItem:
            return STRING_LITERAL("runtime.scheduleWorkItem");
        case JsThreadDispatchReason::WarmUpValueMarshaller:
            return STRING_LITERAL("runtime.warmUpValueMarshaller");
        case JsThreadDispatchReason::ExclusiveJsThreadLock:
            return STRING_LITERAL("runtime.runWithExclusiveJsThreadLock");
        case JsThreadDispatchReason::WorkerPostInit:
            return STRING_LITERAL("runtime.workerPostInit");
        case JsThreadDispatchReason::WorkerPostMessage:
            return STRING_LITERAL("runtime.workerPostMessage");
        case JsThreadDispatchReason::MessagePortReleaseHandle:
            return STRING_LITERAL("runtime.messagePortReleaseHandle");
        case JsThreadDispatchReason::MessagePortDispatch:
            return STRING_LITERAL("runtime.messagePortDispatch");
        case JsThreadDispatchReason::ErrorStackTrace:
            return STRING_LITERAL("runtime.errorStackTrace");
        case JsThreadDispatchReason::TypedArrayConversion:
            return STRING_LITERAL("runtime.typedArrayConversion");
        case JsThreadDispatchReason::JavaScriptRunLoopFlush:
            return STRING_LITERAL("runtime.javaScriptRunLoopFlush");
        case JsThreadDispatchReason::DebuggerTickle:
            return STRING_LITERAL("runtime.debuggerTickle");
        case JsThreadDispatchReason::ANRDetectorAcknowledgement:
            return STRING_LITERAL("runtime.anrDetectorAcknowledgement");
        case JsThreadDispatchReason::ANRDetectorNudge:
            return STRING_LITERAL("runtime.anrDetectorNudge");
        case JsThreadDispatchReason::HotReloadStashData:
            return STRING_LITERAL("runtime.hotReloadStashData");
        case JsThreadDispatchReason::HotReloadRestoreData:
            return STRING_LITERAL("runtime.hotReloadRestoreData");
        case JsThreadDispatchReason::LockAllJSContexts:
            return STRING_LITERAL("runtime.lockAllJSContexts");
        case JsThreadDispatchReason::DaemonClientConnected:
            return STRING_LITERAL("runtime.daemonClientConnected");
        case JsThreadDispatchReason::DaemonClientDisconnected:
            return STRING_LITERAL("runtime.daemonClientDisconnected");
        case JsThreadDispatchReason::DaemonClientPayload:
            return STRING_LITERAL("runtime.daemonClientDidReceiveClientPayload");
        case JsThreadDispatchReason::SetDefaultViewManagerContext:
            return STRING_LITERAL("runtime.setDefaultViewManagerContext");
        case JsThreadDispatchReason::DumpLogs:
            return STRING_LITERAL("runtime.dumpLogs");
        case JsThreadDispatchReason::DumpHeap:
            return STRING_LITERAL("runtime.dumpHeap");
        case JsThreadDispatchReason::StartProfiling:
            return STRING_LITERAL("runtime.startProfiling");
        case JsThreadDispatchReason::StopProfiling:
            return STRING_LITERAL("runtime.stopProfiling");
    }
    return STRING_LITERAL("runtime.dispatch");
}

void JavaScriptRuntime::dispatchOnJsThread(Ref<Context> ownerContext,
                                           JavaScriptTaskScheduleType scheduleType,
                                           uint32_t delayMs,
                                           JavaScriptThreadTask&& function) {
    dispatchOnJsThreadImpl(std::move(ownerContext), scheduleType, delayMs, StringBox(), std::move(function));
}

void JavaScriptRuntime::dispatchOnJsThread(Ref<Context> ownerContext,
                                           const StringBox& attribution,
                                           JavaScriptTaskScheduleType scheduleType,
                                           uint32_t delayMs,
                                           JavaScriptThreadTask&& function) {
    dispatchOnJsThreadImpl(std::move(ownerContext),
                           scheduleType,
                           delayMs,
                           anrDiagnosticsEnabled() ? attribution : StringBox(),
                           std::move(function));
}

void JavaScriptRuntime::dispatchOnJsThread(JsThreadDispatchReason reason,
                                           JavaScriptTaskScheduleType scheduleType,
                                           uint32_t delayMs,
                                           JavaScriptThreadTask&& function) {
    auto attribution = anrDiagnosticsEnabled() ? dispatchReasonName(reason) : StringBox();
    dispatchOnJsThreadImpl(nullptr, scheduleType, delayMs, std::move(attribution), std::move(function));
}

void JavaScriptRuntime::dispatchOnJsThread(const StringBox& attribution,
                                           JavaScriptTaskScheduleType scheduleType,
                                           uint32_t delayMs,
                                           JavaScriptThreadTask&& function) {
    SC_ASSERT(!anrDiagnosticsEnabled() || !attribution.isEmpty());
    auto dispatchAttribution = anrDiagnosticsEnabled() ? attribution : StringBox();
    dispatchOnJsThreadImpl(nullptr, scheduleType, delayMs, std::move(dispatchAttribution), std::move(function));
}

void JavaScriptRuntime::dispatchOnJsThreadImpl(Ref<Context> ownerContext,
                                               JavaScriptTaskScheduleType scheduleType,
                                               uint32_t delayMs,
                                               StringBox dispatchAttribution,
                                               JavaScriptThreadTask&& function) {
    // Refused like a dispatch after the JS queue is torn down: the sync path below reads the host's
    // MainThreadManager before the task's own check could run.
    if (_hostTornDown) {
        return;
    }
    auto isOffJsThread = scheduleType == JavaScriptTaskScheduleTypeAlwaysAsync || !_dispatchQueue->isCurrent();
    if (isOffJsThread && _refuseDispatchAfterJsQueueTeardown) {
        // A disposed TaskQueue destroys a rejected task inline on the enqueuing thread. The task's
        // RetainedContext can be the context's last disposables retain, so that drop would dispose
        // JS-backed objects (e.g. ObjectValueMarshaller class delegates) off the JS thread while
        // teardown is still using the JS context (COMPOSER-6339). Refuse before the task is built.
        // Sync dispatches are refused too: a disposed queue either runs the barrier inline on the
        // calling thread (dropping the RetainedContext there) or, with sync calls disabled in the
        // calling thread, drops the async wrapper and breaks the promise sync() waits on.
        // Held across the enqueue so teardown cannot dispose the queue between the check and it.
        std::unique_lock<RecursiveMutex> lock(_jsQueueTeardownMutex);
        if (_jsQueueTornDown) {
            return;
        }
        auto dispatchFunc =
            makeJsThreadDispatchFunction(ownerContext != nullptr ? std::move(ownerContext) : Ref(_globalContext),
                                         std::move(function),
                                         std::move(dispatchAttribution));
        if (scheduleType == JavaScriptTaskScheduleTypeAlwaysAsync) {
            _dispatchQueue->asyncAfter(std::move(dispatchFunc), std::chrono::milliseconds(delayMs));
        } else if (scheduleType == JavaScriptTaskScheduleTypeAlwaysSync) {
            // Blocking on the JS thread while holding the lock would deadlock against teardownOnJsThread,
            // which takes it before disposing the queue. A teardown that lands after this unlock is the
            // narrow race the old path always had.
            lock.unlock();
            SC_ASSERT(!(_isWorker && _mainThreadManager.currentThreadIsMainThread()),
                      "The main thread must never dispatch synchronously into a worker runtime");
            _dispatchQueue->sync(dispatchFunc);
        } else {
            _dispatchQueue->async(std::move(dispatchFunc));
        }
        return;
    }

    auto dispatchFunc =
        makeJsThreadDispatchFunction(ownerContext != nullptr ? std::move(ownerContext) : Ref(_globalContext),
                                     std::move(function),
                                     std::move(dispatchAttribution));

    if (scheduleType == JavaScriptTaskScheduleTypeAlwaysAsync) {
        _dispatchQueue->asyncAfter(std::move(dispatchFunc), std::chrono::milliseconds(delayMs));
        return;
    }

    if (_dispatchQueue->isCurrent()) {
        dispatchFunc();
        return;
    }

    if (scheduleType == JavaScriptTaskScheduleTypeAlwaysSync) {
        // A worker's JS thread is allowed to block on the platform main thread (e.g. external
        // surface rasterization), which stays deadlock-free only as long as the main thread
        // never blocks on a worker's JS thread. Keep that edge out of the wait graph.
        SC_ASSERT(!(_isWorker && _mainThreadManager.currentThreadIsMainThread()),
                  "The main thread must never dispatch synchronously into a worker runtime");
        _dispatchQueue->sync(dispatchFunc);
    } else {
        _dispatchQueue->async(std::move(dispatchFunc));
    }
}

void JavaScriptRuntime::dispatchSynchronouslyOnJsThread(JsThreadDispatchReason reason,
                                                        JavaScriptThreadTask&& function) {
    dispatchOnJsThread(reason, JavaScriptTaskScheduleTypeAlwaysSync, 0, std::move(function));
}

void JavaScriptRuntime::dispatchSynchronouslyOnJsThread(const StringBox& attribution, JavaScriptThreadTask&& function) {
    dispatchOnJsThread(attribution, JavaScriptTaskScheduleTypeAlwaysSync, 0, std::move(function));
}

void JavaScriptRuntime::dispatchOnMainThread(DispatchFunction func) {
    _mainThreadManager.dispatch(Context::currentRef(), std::move(func));
}

bool JavaScriptRuntime::isInJsThread() {
    return _dispatchQueue->isCurrent();
}

Ref<Context> JavaScriptRuntime::getLastDispatchedContext() const {
    return _contextManager->getContext(_lastDispatchedContextId.load());
}

void JavaScriptRuntime::setANRDiagnosticsEnabled(bool enabled) {
    _anrDiagnosticsEnabled.store(enabled, std::memory_order_relaxed);
}

void JavaScriptRuntime::setANRFrameDurationsEnabled(bool enabled) {
    _anrFrameDurationsEnabled.store(enabled, std::memory_order_relaxed);
}

bool JavaScriptRuntime::anrDiagnosticsEnabled() const {
    return _anrDiagnosticsEnabled.load(std::memory_order_relaxed);
}

bool JavaScriptRuntime::anrDiagnosticsActiveOnJsThread() {
    return anrDiagnosticsEnabled() && isInJsThread();
}

StringBox JavaScriptRuntime::anrNativeCallNameForTraceSpan(const StringBox& traceName) {
    static constexpr size_t kMaxLength = 128;
    auto end = traceName.indexOf(':').value_or(traceName.length());
    if (end > kMaxLength) {
        end = kMaxLength;
    }
    if (end == traceName.length()) {
        return traceName;
    }
    return traceName.substring(0, end).trimmed();
}

JavaScriptANRAttribution::RestoreToken JavaScriptRuntime::pushNativeCallActivity(const StringBox& name) {
    auto startTime = anrFrameStartTime();
    std::lock_guard<Mutex> lock(_nativeCallActivityMutex);
    _anrAttributionGeneration.fetch_add(1, std::memory_order_relaxed);
    return _anrAttribution.push(name, startTime);
}

void JavaScriptRuntime::popNativeCallActivity(JavaScriptANRAttribution::RestoreToken token) {
    std::lock_guard<Mutex> lock(_nativeCallActivityMutex);
    _anrAttributionGeneration.fetch_add(1, std::memory_order_relaxed);
    _anrAttribution.pop(std::move(token));
}

JavaScriptANRAttribution JavaScriptRuntime::enterANRAttribution(JavaScriptANRAttribution attribution) {
    auto startTime = anrFrameStartTime();
    std::lock_guard<Mutex> lock(_nativeCallActivityMutex);
    // A task taken off the queue starts its inherited frames now: they were open in the dispatching task,
    // not on the thread. A task run inline inside another keeps their start times, since the enclosing
    // task's frames are still open around it.
    if (_anrAttribution.empty()) {
        attribution.setStartTime(startTime);
    }
    _anrAttributionGeneration.fetch_add(1, std::memory_order_relaxed);
    std::swap(_anrAttribution, attribution);
    return attribution;
}

void JavaScriptRuntime::restoreANRAttribution(JavaScriptANRAttribution previous) {
    std::lock_guard<Mutex> lock(_nativeCallActivityMutex);
    _anrAttributionGeneration.fetch_add(1, std::memory_order_relaxed);
    _anrAttribution = std::move(previous);
}

JavaScriptANRAttribution::TimePoint JavaScriptRuntime::anrFrameStartTime() const {
    return _anrFrameDurationsEnabled.load(std::memory_order_relaxed) ? std::chrono::steady_clock::now() :
                                                                       JavaScriptANRAttribution::TimePoint();
}

Shared<const JavaScriptANRAttribution> JavaScriptRuntime::captureANRAttribution(const Context& ownerContext,
                                                                                const StringBox& dispatchAttribution) {
    if (!anrDiagnosticsEnabled()) {
        return nullptr;
    }

    JavaScriptANRAttribution attribution;
    StringBox dispatcherScopeName;
    // Another thread submitting work is not a child of the task currently running on this runtime.
    if (isInJsThread()) {
        std::lock_guard<Mutex> lock(_nativeCallActivityMutex);
        attribution = _anrAttribution;
        auto* dispatcherContext = ContextBase::current();
        if (dispatcherContext != nullptr) {
            dispatcherScopeName = dispatcherContext->getScopeName();
        }
    }
    auto startTime = anrFrameStartTime();
    // A scoped runtime's scope name is the owner label its creator passed in. Record it where work enters
    // the runtime, not on every task the runtime dispatches to itself.
    if (ownerContext.getScopeName() != dispatcherScopeName) {
        attribution.push(ownerContext.getScopeName(), startTime);
    }
    attribution.push(dispatchAttribution, startTime);
    if (attribution.empty()) {
        return nullptr;
    }
    return makeShared<JavaScriptANRAttribution>(std::move(attribution));
}

bool JavaScriptRuntime::isReadyForANRDetection() const {
    return _bootstrapCompleted;
}

const StringBox& JavaScriptRuntime::getCallbackAttribution() {
    SC_ASSERT(isInJsThread());
    return _callbackAttribution;
}

StringBox JavaScriptRuntime::getInnermostANRAttributionLabel() const {
    std::lock_guard<Mutex> lock(_nativeCallActivityMutex);
    return _anrAttribution.getInnermostLabel();
}

std::string JavaScriptRuntime::getANRAttributionInfo() const {
    return formatANRAttributionInfo();
}

uint64_t JavaScriptRuntime::getANRAttributionGeneration() const {
    return _anrAttributionGeneration.load(std::memory_order_relaxed);
}

uint64_t JavaScriptRuntime::copyANRAttribution(JavaScriptANRAttribution& attribution) const {
    std::lock_guard<Mutex> lock(_nativeCallActivityMutex);
    attribution = _anrAttribution;
    return _anrAttributionGeneration.load(std::memory_order_relaxed);
}

std::string JavaScriptRuntime::formatANRAttributionInfo() const {
    if (!anrDiagnosticsEnabled()) {
        return {};
    }

    JavaScriptANRAttribution attribution;
    {
        std::lock_guard<Mutex> lock(_nativeCallActivityMutex);
        attribution = _anrAttribution;
    }
    std::optional<JavaScriptANRAttribution::TimePoint> now;
    if (_anrFrameDurationsEnabled.load(std::memory_order_relaxed)) {
        now = std::chrono::steady_clock::now();
    }
    auto info = attribution.format(now);

    // The JS queue is serial, so the last dispatched context belongs to the task that is currently
    // running (the stuck one when this is read during an ANR).
    auto lastDispatchedContext = getLastDispatchedContext();
    if (lastDispatchedContext != nullptr) {
        const auto& module = lastDispatchedContext->getPath().getResourceId().bundleName;
        if (!module.isEmpty()) {
            info += " [module: " + module.slowToString() + "]";
        }
    }

    return info;
}

DispatchFunction JavaScriptRuntime::makeJsThreadDispatchFunction(Ref<Context>&& ownerContext,
                                                                 JavaScriptThreadTask&& jsTask,
                                                                 StringBox dispatchAttribution) {
    SC_ASSERT(ownerContext != nullptr);
    auto attribution = captureANRAttribution(*ownerContext, dispatchAttribution);
    return [this,
            // Retain the runtime for the task's lifetime so an in-flight JS-thread task can't have a
            // member freed under it by a runtime whose last external ref was dropped on another thread.
            // With this held, the final ref is released here on the JS thread when the task completes,
            // so ~JavaScriptRuntime runs on the JS thread and its teardown join is a no-op self-join --
            // never a cross-thread block that could deadlock against a task synchronously waiting on the
            // dropping thread. Gated by the same kill switch as the destructor join.
            retainedSelf = (_joinJsThreadOnTeardown ? strongSmallRef(this) : Ref<JavaScriptRuntime>()),
            retainedContext = RetainedContext(std::move(ownerContext)),
            jsTask = std::move(jsTask),
            callbackAttribution = anrDiagnosticsActiveOnJsThread() ? _callbackAttribution : StringBox(),
            attribution = std::move(attribution)]() {
        if (_hostTornDown) {
            return;
        }
        // _running is cleared only by onInitError (teardownOnJsThread no longer clears it), so
        // !_running here uniquely means module-loader init failed while the context is still
        // non-null. Refuse: queued work must not run against a runtime that never finished
        // initializing, even under cooperative termination. A normal teardown drain keeps _running
        // true, so this does not block the drain -- liveness for that path is gated on the context.
        if (_javaScriptContext == nullptr || !_running) {
            return;
        }
        // Aggressive teardown flips _isDisposed from another thread and only queues teardownOnJsThread,
        // so skipping disposed work here can silently drop an in-flight bridge call and crash its caller
        // on the undefined result. Cooperative mode instead drains: in-flight and already-queued work
        // runs (the context is still alive, since teardownOnJsThread is serialized after it on this
        // serial queue), then teardown destroys the context and later calls are refused by the check
        // above.
        if (_isDisposed && !_cooperativeTermination) {
            return;
        }

        const auto& ownerContext = retainedContext.context;
        _lastDispatchedContextId = ownerContext->getContextId();

        ownerContext->withAttribution([&]() {
            auto isSync = _dispatchQueue->isRunningSync();

            auto module = ownerContext->getPath().getResourceId().bundleName;
            ScopedMetrics metrics = isSync ? Metrics::thresholdedScopedSlowSyncJsCall(getMetrics(), module) :
                                             Metrics::thresholdedScopedSlowAsyncJsCall(getMetrics(), module);
            auto& jsContext = *_javaScriptContext;

            JavaScriptContextEntry contextEntry(ownerContext);
            JSExceptionTracker exceptionTracker(jsContext);
            {
                // VM exit can drain microtasks that enqueue children of this dispatch.
                ScopedANRAttribution attributionScope(*this, attribution.get());
                JavaScriptEntryParameters jsEntry(jsContext, exceptionTracker, ownerContext);
                {
                    ScopedCallbackAttribution callbackScope(this, callbackAttribution);
                    jsTask(jsEntry);
                }
            }

            if (!exceptionTracker) {
                handleUncaughtJsError(jsContext, ownerContext, exceptionTracker);
            }
        });
    };
}

void JavaScriptRuntime::onInitError(std::string_view failingAction, const Error& error) {
    _running = false;
    if (_isDisposed || (_javaScriptContext != nullptr && _javaScriptContext->executionTerminationRequested())) {
        return;
    }

    handleUncaughtJsErrorNoHandler(
        nullptr,
        error.rethrow(STRING_FORMAT("Fatal init error with performing action '{}'", failingAction)),
        /* isUnhandledPromise */ false,
        /* shouldCrash */ true);
}

void JavaScriptRuntime::onRecoverableError(std::string_view failingAction, JSExceptionTracker& exceptionTracker) {
    onRecoverableError(failingAction, exceptionTracker.extractError());
}

void JavaScriptRuntime::onRecoverableError(std::string_view failingAction, const Error& error) {
    handleUncaughtJsErrorNoHandler(
        nullptr,
        error.rethrow(STRING_FORMAT("Recoverable JS Error while performing action '{}'", failingAction)),
        /* isUnhandledPromise */ false,
        /* shouldCrash */ false);
}

void JavaScriptRuntime::handleUncaughtJsError(IJavaScriptContext& jsContext,
                                              const Ref<Context>& ownerContext,
                                              JSExceptionTracker& exceptionTracker) {
    bool shouldCrash = false;
    if (_uncaughtExceptionHandler != nullptr) {
        auto exception = exceptionTracker.getExceptionAndClear();
        if (notifyErrorHandler(jsContext, _uncaughtExceptionHandler, ownerContext, exception.get(), shouldCrash)) {
            return;
        }
        // Notify failed, store exception back
        exceptionTracker.storeException(std::move(exception));
    }

    auto error = exceptionTracker.extractError();
    handleUncaughtJsErrorNoHandler(ownerContext, error, /* isUnhandledPromise */ false, shouldCrash);
}

void JavaScriptRuntime::handleUncaughtJsError(IJavaScriptContext& jsContext,
                                              const Ref<Context>& ownerContext,
                                              const Error& error,
                                              bool isUnhandledPromise) {
    bool shouldCrash = false;
    if (_uncaughtExceptionHandler != nullptr) {
        JSExceptionTracker exceptionTracker(jsContext);
        auto jsError = convertValdiErrorToJSError(jsContext, error, exceptionTracker);
        if (exceptionTracker) {
            if (notifyErrorHandler(jsContext, _uncaughtExceptionHandler, ownerContext, jsError.get(), shouldCrash)) {
                return;
            }
        } else {
            exceptionTracker.clearError();
        }
    }

    handleUncaughtJsErrorNoHandler(ownerContext, error, isUnhandledPromise, shouldCrash);
}

void JavaScriptRuntime::handleUncaughtJsErrorNoHandler(const Ref<Context>& ownerContext,
                                                       const Error& error,
                                                       bool isUnhandledPromise,
                                                       bool shouldCrash) {
    StringBox moduleName;

    const auto& metrics = getMetrics();
    if (ownerContext != nullptr) {
        // Attributed call
        moduleName = ownerContext->getPath().getResourceId().bundleName;
        if (metrics != nullptr) {
            if (!moduleName.isEmpty()) {
                metrics->emitUncaughtError(moduleName);
            } else {
                metrics->emitUncaughtError();
            }
        }
    } else {
        if (metrics != nullptr) {
            metrics->emitUncaughtError();
        }
    }

    StringBox errorMessage;

    if (isUnhandledPromise) {
        if (!moduleName.isEmpty()) {
            errorMessage = STRING_FORMAT("Unhandled rejected JS promise in '{}': {}", moduleName, error);
        } else {
            errorMessage = STRING_FORMAT("Unhandled rejected JS promise: {}", error);
        }
    } else {
        if (!moduleName.isEmpty()) {
            errorMessage = STRING_FORMAT("Uncaught JS error in '{}': {}", moduleName, error);
        } else {
            errorMessage = STRING_FORMAT("Uncaught JS error: {}", error);
        }
    }

    auto errorMessageStr = errorMessage.slowToString();

    _logger->log(LogTypeError, errorMessageStr);

    if (auto listener = getListener()) {
        if (error.hasStack() || snap::kIsDevBuild) {
            listener->onDebugMessage(LogTypeError, errorMessage);
        }
        listener->onUncaughtJsError(moduleName, error);
    }

    if (shouldCrash) {
        SC_ABORT(errorMessageStr.c_str());
    }

    if (ownerContext != nullptr) {
        ownerContext->onRuntimeIssue(errorMessage, true);
    }
}

const Ref<Metrics>& JavaScriptRuntime::getMetrics() const {
    return _resourceManager.getMetrics();
}

void JavaScriptRuntime::startProfiling() {
    constexpr auto reason = JsThreadDispatchReason::StartProfiling;
    dispatchOnJsThreadAsync(reason, [](JavaScriptEntryParameters& entry) { entry.jsContext.startProfiling(); });
}

void JavaScriptRuntime::stopProfiling(Function<void(const Result<std::vector<std::string>>&)> onComplete) {
    constexpr auto reason = JsThreadDispatchReason::StopProfiling;
    dispatchOnJsThreadAsync(reason, [completion = std::move(onComplete)](JavaScriptEntryParameters& entry) {
        completion(entry.jsContext.stopProfiling());
    });
}

ILogger& JavaScriptRuntime::getLogger() const {
    return *_logger;
}

TimePoint JavaScriptRuntime::getPerformanceTimeOrigin() const {
    return TimePoint::fromChrono(_upTime.getStartTime());
}

Result<BytesView> JavaScriptRuntime::dumpHeap() {
    if constexpr (Valdi::shouldEnableJsHeapDump()) {
        Result<BytesView> result;
        constexpr auto reason = JsThreadDispatchReason::DumpHeap;
        dispatchSynchronouslyOnJsThread(reason, [this, &result](JavaScriptEntryParameters& entry) {
            std::vector<IJavaScriptContext*> jsContexts;

            lockAllJSContexts(jsContexts, [&]() {
                result = _javaScriptBridge.dumpHeap(
                    std::span<IJavaScriptContext*>(jsContexts.data(), jsContexts.size()), entry.exceptionTracker);
            });

            if (!entry.exceptionTracker) {
                result = entry.exceptionTracker.extractError();
            }
        });

        return result;
    } else {
        return BytesView();
    }
}

Result<Ref<Context>> JavaScriptRuntime::getContextForId(ContextId contextId) const {
    // We lookup in the ContextManager first, to handle both contexts that are created externally
    // and contexts that are created directly in JS (which happens when running tests)
    Ref<Context> context = _contextManager->getContext(contextId);
    if (context == nullptr) {
        // Fallback on a lookup on our contextHandler, in case the context was destroyed outside of the js thread
        return _contextHandler->getContextForId(contextId);
    }
    return context;
}

} // namespace Valdi
