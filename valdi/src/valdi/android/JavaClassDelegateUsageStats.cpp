//
//  JavaClassDelegateUsageStats.cpp
//  valdi-android
//

#include "valdi/android/JavaClassDelegateUsageStats.hpp"

#if VALDI_MARSHALLER_USAGE_STATS

#include <android/log.h>
#include <chrono>

namespace ValdiAndroid {

namespace {

constexpr const char* kLogTag = "ValdiMarshallerUsage";

const char* kindName(JavaClassDelegateKind kind) {
    switch (kind) {
        case JavaClassDelegateKind::Class:
            return "class";
        case JavaClassDelegateKind::Interface:
            return "interface";
        case JavaClassDelegateKind::StringEnum:
            return "string_enum";
        case JavaClassDelegateKind::IntEnum:
            return "int_enum";
        case JavaClassDelegateKind::Untyped:
            return "untyped";
        case JavaClassDelegateKind::FunctionClass:
            return "function_class";
    }
    return "unknown";
}

long long uptimeMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

} // namespace

void JavaClassDelegateUsageStats::onCreated(const Valdi::StringBox& className, JavaClassDelegateKind kind) {
    _className = className;
    _kind = kind;
    __android_log_print(
        ANDROID_LOG_INFO, kLogTag, "create t=%lld kind=%s class=%s", uptimeMs(), kindName(kind), className.getCStr());
}

void JavaClassDelegateUsageStats::onUsed(JavaClassDelegateUse use, const char* entryPoint) {
    auto bit = static_cast<uint8_t>(use);
    if ((_uses.load(std::memory_order_relaxed) & bit) != 0) {
        return;
    }
    auto previous = _uses.fetch_or(bit, std::memory_order_relaxed);
    if ((previous & bit) != 0) {
        return;
    }
    __android_log_print(ANDROID_LOG_INFO,
                        kLogTag,
                        "use t=%lld kind=%s use=%u entry=%s class=%s",
                        uptimeMs(),
                        kindName(_kind),
                        static_cast<unsigned>(bit),
                        entryPoint,
                        _className.getCStr());
}

void logJavaClassDescriptorSource(const char* source, const Valdi::StringBox& className) {
    __android_log_print(
        ANDROID_LOG_INFO, kLogTag, "descriptor t=%lld source=%s class=%s", uptimeMs(), source, className.getCStr());
}

} // namespace ValdiAndroid

#endif
