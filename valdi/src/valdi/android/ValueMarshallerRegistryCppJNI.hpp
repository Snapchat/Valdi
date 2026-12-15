#include "valdi/android/AndroidValueMarshallerRegistry.hpp"
#include "valdi_core/jni/JNIMethodUtils.hpp"
#include "valdi_core/jni/JavaUtils.hpp"
#include <fbjni/fbjni.h>

namespace fbjni = facebook::jni;

namespace ValdiAndroid {

class ValueMarshallerRegistryCppJNI : public fbjni::JavaClass<ValueMarshallerRegistryCppJNI> {
public:
    static constexpr auto kJavaDescriptor = "Lcom/snap/valdi/schema/ValdiValueMarshallerRegistryCpp;";

    // NOLINTNEXTLINE
    static jlong nativeCreate(fbjni::alias_ref<fbjni::JClass> /* clazz */) {
        auto registry = Valdi::makeShared<AndroidValueMarshallerRegistry>();
        return ValdiAndroid::bridgeRetain(registry.get());
    }

    // NOLINTNEXTLINE
    static void nativeDestroy(fbjni::alias_ref<fbjni::JClass> /* clazz */, jlong ptr) {
        ValdiAndroid::bridgeRelease(ptr);
    }

    // NOLINTNEXTLINE
    static void nativeSetDescriptorClosureEnabled(fbjni::alias_ref<fbjni::JClass> /* clazz */,
                                                  jlong ptr,
                                                  jboolean enabled) {
        auto registry = bridge<AndroidValueMarshallerRegistry>(ptr);
        registry->setDescriptorClosureEnabled(enabled != JNI_FALSE);
    }

    // NOLINTNEXTLINE
    static void nativeSetLazyFunctionReturnMarshallerEnabled(fbjni::alias_ref<fbjni::JClass> /* clazz */,
                                                             jlong ptr,
                                                             jboolean enabled) {
        auto registry = bridge<AndroidValueMarshallerRegistry>(ptr);
        registry->setLazyFunctionReturnMarshallerEnabled(enabled != JNI_FALSE);
    }

    // NOLINTNEXTLINE
    static void nativeSetLazyClassBindingEnabled(fbjni::alias_ref<fbjni::JClass> /* clazz */,
                                                 jlong ptr,
                                                 jboolean enabled) {
        auto registry = bridge<AndroidValueMarshallerRegistry>(ptr);
        registry->setLazyClassBindingEnabled(enabled != JNI_FALSE);
    }

    // NOLINTNEXTLINE
    static void nativeSetLazyClassBindingValidationEnabled(fbjni::alias_ref<fbjni::JClass> /* clazz */,
                                                           jlong ptr,
                                                           jboolean enabled) {
        auto registry = bridge<AndroidValueMarshallerRegistry>(ptr);
        registry->setLazyClassBindingValidationEnabled(enabled != JNI_FALSE);
    }

    // NOLINTNEXTLINE
    static void nativeBindClass(fbjni::alias_ref<fbjni::JClass> /* clazz */, jlong ptr, jstring className) {
        auto registry = bridge<AndroidValueMarshallerRegistry>(ptr);
        auto result = registry->bindClass(toInternedString(JavaEnv(), className));
        if (!result) {
            throwJavaValdiException(JavaEnv::getUnsafeEnv(), result.error());
        }
    }

    // NOLINTNEXTLINE
    static jint nativeBindAllDescriptorClasses(fbjni::alias_ref<fbjni::JClass> /* clazz */, jlong ptr) {
        auto registry = bridge<AndroidValueMarshallerRegistry>(ptr);
        jint count = 0;
        for (const auto& className : registry->getDescriptorClassNames()) {
            auto result = registry->bindClass(className);
            if (!result) {
                throwJavaValdiException(JavaEnv::getUnsafeEnv(), result.error());
                return count;
            }
            count++;
        }
        return count;
    }

    // NOLINTNEXTLINE
    static void nativeRegisterDescriptorBlob(fbjni::alias_ref<fbjni::JClass> /* clazz */,
                                             jlong ptr,
                                             jobject byteBuffer) {
        auto registry = bridge<AndroidValueMarshallerRegistry>(ptr);
        registry->registerDescriptorBlob(JavaValue::unsafeMakeObject(byteBuffer));
    }

    // NOLINTNEXTLINE
    static jint nativeMarshallObject(fbjni::alias_ref<fbjni::JClass> /* clazz */,
                                     jlong ptr,
                                     jstring className,
                                     jlong marshallerHandle,
                                     jobject object) {
        auto registry = bridge<AndroidValueMarshallerRegistry>(ptr);
        auto classNameCpp = toInternedString(JavaEnv(), className);
        auto* marshaller = unwrapMarshaller(JavaEnv::getUnsafeEnv(), marshallerHandle);

        auto result = registry->marshallObject(classNameCpp, JavaValue::unsafeMakeObject(object));
        if (!result) {
            throwJavaValdiException(JavaEnv::getUnsafeEnv(), result.error());
            return static_cast<jint>(0);
        }

        return static_cast<jint>(marshaller->push(result.moveValue()));
    }

    // NOLINTNEXTLINE
    static jobject nativeMarshallObjectAsMap(fbjni::alias_ref<fbjni::JClass> /* clazz */,
                                             jlong ptr,
                                             jstring className,
                                             jobject object) {
        auto registry = bridge<AndroidValueMarshallerRegistry>(ptr);
        auto classNameCpp = toInternedString(JavaEnv(), className);

        auto result = registry->marshallObject(classNameCpp, JavaValue::unsafeMakeObject(object));
        if (!result) {
            throwJavaValdiException(JavaEnv::getUnsafeEnv(), result.error());
            return nullptr;
        }

        return toJavaObject(JavaEnv(), result.value()).releaseObject();
    }

    // NOLINTNEXTLINE
    static jobject nativeUnmarshallObject(fbjni::alias_ref<fbjni::JClass> /* clazz */,
                                          jlong ptr,
                                          jstring className,
                                          jlong marshallerHandle,
                                          jint objectIndex) {
        auto registry = bridge<AndroidValueMarshallerRegistry>(ptr);
        auto classNameCpp = toInternedString(JavaEnv(), className);
        auto* marshaller = unwrapMarshaller(JavaEnv::getUnsafeEnv(), marshallerHandle);

        auto result =
            registry->unmarshallObject(classNameCpp, marshaller->getOrUndefined(static_cast<int>(objectIndex)));
        if (!result) {
            throwJavaValdiException(JavaEnv::getUnsafeEnv(), result.error());
            return nullptr;
        }

        return result.value().releaseObject();
    }

    // NOLINTNEXTLINE
    static void nativeSetActiveSchema(fbjni::alias_ref<fbjni::JClass> /* clazz */,
                                      jlong ptr,
                                      jstring className,
                                      jlong marshallerHandle) {
        auto registry = bridge<AndroidValueMarshallerRegistry>(ptr);
        auto classNameCpp = toInternedString(JavaEnv(), className);
        auto* marshaller = unwrapMarshaller(JavaEnv::getUnsafeEnv(), marshallerHandle);

        auto result = registry->setActiveSchemaInMarshaller(classNameCpp, *marshaller);
        if (!result) {
            throwJavaValdiException(JavaEnv::getUnsafeEnv(), result.error());
        }
    }

    // NOLINTNEXTLINE
    static jobject nativeGetEnumValue(fbjni::alias_ref<fbjni::JClass> /* clazz */,
                                      jlong ptr,
                                      jstring className,
                                      jobject enumValue) {
        auto registry = bridge<AndroidValueMarshallerRegistry>(ptr);
        auto classNameCpp = toInternedString(JavaEnv(), className);

        auto result = registry->getEnumValue(classNameCpp, JavaValue::unsafeMakeObject(enumValue));
        if (!result) {
            throwJavaValdiException(JavaEnv::getUnsafeEnv(), result.error());
        }

        return toJavaObject(JavaEnv(), result.value()).releaseObject();
    }

    static void registerNatives() {
        javaClassStatic()->registerNatives({
            makeNativeMethod("nativeCreate", ValueMarshallerRegistryCppJNI::nativeCreate),
            makeNativeMethod("nativeDestroy", ValueMarshallerRegistryCppJNI::nativeDestroy),
            makeNativeMethod("nativeSetDescriptorClosureEnabled",
                             ValueMarshallerRegistryCppJNI::nativeSetDescriptorClosureEnabled),
            makeNativeMethod("nativeSetLazyFunctionReturnMarshallerEnabled",
                             ValueMarshallerRegistryCppJNI::nativeSetLazyFunctionReturnMarshallerEnabled),
            makeNativeMethod("nativeRegisterDescriptorBlob",
                             ValueMarshallerRegistryCppJNI::nativeRegisterDescriptorBlob),
            makeNativeMethod("nativeSetLazyClassBindingEnabled",
                             ValueMarshallerRegistryCppJNI::nativeSetLazyClassBindingEnabled),
            makeNativeMethod("nativeSetLazyClassBindingValidationEnabled",
                             ValueMarshallerRegistryCppJNI::nativeSetLazyClassBindingValidationEnabled),
            makeNativeMethod("nativeBindClass", ValueMarshallerRegistryCppJNI::nativeBindClass),
            makeNativeMethod("nativeBindAllDescriptorClasses",
                             ValueMarshallerRegistryCppJNI::nativeBindAllDescriptorClasses),
            makeNativeMethod("nativeMarshallObject", ValueMarshallerRegistryCppJNI::nativeMarshallObject),
            makeNativeMethod("nativeMarshallObjectAsMap", ValueMarshallerRegistryCppJNI::nativeMarshallObjectAsMap),
            makeNativeMethod("nativeUnmarshallObject", ValueMarshallerRegistryCppJNI::nativeUnmarshallObject),
            makeNativeMethod("nativeSetActiveSchema", ValueMarshallerRegistryCppJNI::nativeSetActiveSchema),
            makeNativeMethod("nativeGetEnumValue", ValueMarshallerRegistryCppJNI::nativeGetEnumValue),
        });
    }
};

} // namespace ValdiAndroid
