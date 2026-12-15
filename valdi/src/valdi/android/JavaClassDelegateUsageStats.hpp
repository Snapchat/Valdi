//
//  JavaClassDelegateUsageStats.hpp
//  valdi-android
//

#pragma once

#include "valdi_core/cpp/Utils/StringBox.hpp"
#include <atomic>
#include <cstdint>

// Debug-only instrumentation that records which marshallable class delegates are created during
// schema resolution and which of them are ever used through one of the 5 platform entry points
// (newObject, getProperty, newProxy, newEnum, enumCaseToValue). Used to size the lazy JVM binding
// work: a delegate that is created but never used paid class load/link/init for nothing.
//
// On by default in builds without NDEBUG. Enable in an optimized build with
// --copt=-DVALDI_MARSHALLER_USAGE_STATS=1. Events are logged to logcat under the
// "ValdiMarshallerUsage" tag; see valdi/scripts/marshaller_usage_report.py.
#ifndef VALDI_MARSHALLER_USAGE_STATS
#ifdef NDEBUG
#define VALDI_MARSHALLER_USAGE_STATS 0
#else
#define VALDI_MARSHALLER_USAGE_STATS 1
#endif
#endif

namespace ValdiAndroid {

enum class JavaClassDelegateKind : uint8_t {
    Class = 0,
    Interface,
    StringEnum,
    IntEnum,
    Untyped,
    FunctionClass,
};

enum class JavaClassDelegateUse : uint8_t {
    // Kotlin -> JS: getProperty, newProxy, enumCaseToValue.
    Marshall = 1 << 0,
    // JS -> Kotlin: newObject, newEnum.
    Unmarshall = 1 << 1,
    // newObject on an interface, which is the only use of its generated _Proxy class.
    ProxyClass = 1 << 2,
};

#if VALDI_MARSHALLER_USAGE_STATS

class JavaClassDelegateUsageStats {
public:
    void onCreated(const Valdi::StringBox& className, JavaClassDelegateKind kind);
    void onUsed(JavaClassDelegateUse use, const char* entryPoint);

private:
    Valdi::StringBox _className;
    JavaClassDelegateKind _kind = JavaClassDelegateKind::Class;
    std::atomic<uint8_t> _uses{0};
};

// Logs where a class's marshaller descriptor came from: "blob", "closure" or "annotation".
void logJavaClassDescriptorSource(const char* source, const Valdi::StringBox& className);

#define VALDI_RECORD_DELEGATE_USE(delegate, use, entryPoint) (delegate).usageStats().onUsed(use, entryPoint)
#define VALDI_LOG_DESCRIPTOR_SOURCE(source, className) logJavaClassDescriptorSource(source, className)
#define VALDI_LOG_DELEGATE_BIND(className) logJavaClassDescriptorSource("lazy_bind", className)

#else

#define VALDI_RECORD_DELEGATE_USE(delegate, use, entryPoint)
#define VALDI_LOG_DESCRIPTOR_SOURCE(source, className)
#define VALDI_LOG_DELEGATE_BIND(className)

#endif

} // namespace ValdiAndroid
