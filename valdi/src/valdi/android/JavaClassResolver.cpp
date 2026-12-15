//
//  JavaClassResolver.cpp
//  valdi-android
//

#include "valdi/android/JavaClassResolver.hpp"
#include "utils/debugging/Assert.hpp"
#include "valdi/android/ValdiMarshallableObjectDescriptorJavaClass.hpp"
#include "valdi_core/jni/JavaEnv.hpp"
#include <android/log.h>
#include <atomic>
#include <mutex>

namespace ValdiAndroid {

namespace {

std::once_flag gClassLoaderOnce;
// Global ref owned for the process lifetime; published after gLoadClassMethod.
std::atomic<jobject> gClassLoader{nullptr};
jmethodID gLoadClassMethod = nullptr;

} // namespace

void cacheMarshallableClassLoader() {
    std::call_once(gClassLoaderOnce, []() {
        auto* env = JavaEnv::getUnsafeEnv();
        const auto& descriptorClass = ValdiMarshallableObjectDescriptorJavaClass::get();

        auto* classClass = env->FindClass("java/lang/Class");
        auto* getClassLoader = env->GetMethodID(classClass, "getClassLoader", "()Ljava/lang/ClassLoader;");
        auto* classLoader = env->CallObjectMethod(descriptorClass.cls.getClass(), getClassLoader);
        auto* classLoaderClass = env->FindClass("java/lang/ClassLoader");
        gLoadClassMethod = env->GetMethodID(classLoaderClass, "loadClass", "(Ljava/lang/String;)Ljava/lang/Class;");

        if (env->ExceptionCheck() != JNI_FALSE) {
            env->ExceptionClear();
        } else if (classLoader != nullptr && gLoadClassMethod != nullptr) {
            gClassLoader.store(env->NewGlobalRef(classLoader), std::memory_order_release);
        }

        env->DeleteLocalRef(classLoader);
        env->DeleteLocalRef(classLoaderClass);
        env->DeleteLocalRef(classClass);
    });
}

JavaClass resolveMarshallableClassOrAbort(const Valdi::StringBox& className) {
    auto jvmClassName = className.replacing('.', '/');
    auto result = JavaClass::resolve(JavaEnv(), jvmClassName.getCStr());
    if (result) {
        return result.moveValue();
    }

    auto* classLoader = gClassLoader.load(std::memory_order_acquire);
    if (classLoader != nullptr) {
        auto* env = JavaEnv::getUnsafeEnv();
        auto* jClassName = env->NewStringUTF(className.getCStr());
        auto* cls = static_cast<jclass>(env->CallObjectMethod(classLoader, gLoadClassMethod, jClassName));
        env->DeleteLocalRef(jClassName);
        if (env->ExceptionCheck() != JNI_FALSE) {
            env->ExceptionClear();
        } else if (cls != nullptr) {
            JavaClass javaClass(JavaEnv(), cls);
            env->DeleteLocalRef(cls);
            return javaClass;
        }
    }

    __android_log_print(ANDROID_LOG_ERROR, "Valdi", "Could not resolve marshallable class '%s'", className.getCStr());
    SC_ABORT("Could not resolve marshallable class");
    return JavaClass();
}

} // namespace ValdiAndroid
