package com.snap.valdi.schema

import androidx.annotation.Keep
import com.snap.valdi.exceptions.ValdiException
import com.snap.valdi.utils.ValdiMarshaller
import com.snapchat.client.valdi.utils.NativeHandleWrapper
import java.nio.ByteBuffer

@Keep
class ValdiValueMarshallerRegistryCpp: NativeHandleWrapper(nativeCreate()), ValdiValueMarshallerRegistry {

    private val classDelegateManager = ValdiClassDelegateManager()

    override fun destroyHandle(handle: Long) {
        nativeDestroy(handle)
    }

    override fun setDescriptorClosureEnabled(enabled: Boolean) {
        nativeSetDescriptorClosureEnabled(nativeHandle, enabled)
    }

    override fun setLazyFunctionReturnMarshallerEnabled(enabled: Boolean) {
        nativeSetLazyFunctionReturnMarshallerEnabled(nativeHandle, enabled)
    }

    @Volatile
    private var lazyClassBindingEnabled = false

    override val isLazyClassBindingEnabled: Boolean
        get() = lazyClassBindingEnabled

    override fun setLazyClassBindingEnabled(enabled: Boolean) {
        nativeSetLazyClassBindingEnabled(nativeHandle, enabled)
        lazyClassBindingEnabled = enabled
    }

    override fun setLazyClassBindingValidationEnabled(enabled: Boolean) {
        nativeSetLazyClassBindingValidationEnabled(nativeHandle, enabled)
    }

    override fun bindClass(cls: Class<*>) {
        nativeBindClass(nativeHandle, cls.name)
    }

    override fun bindAllDescriptorClasses(): Int {
        return nativeBindAllDescriptorClasses(nativeHandle)
    }

    override fun registerDescriptorBlob(blob: ByteBuffer) {
        nativeRegisterDescriptorBlob(nativeHandle, blob)
    }

    override fun marshallObject(cls: Class<*>, marshaller: ValdiMarshaller, obj: Any): Int {
        return nativeMarshallObject(nativeHandle, cls.name, marshaller.nativeHandle, obj)
    }

    override fun marshallObjectAsMap(cls: Class<*>, obj: Any): Map<String, Any?> {
        @Suppress("UNCHECKED_CAST")
        return nativeMarshallObjectAsMap(nativeHandle, cls.name, obj) as Map<String, Any?>
    }

    override fun <T> unmarshallObject(cls: Class<T>, marshaller: ValdiMarshaller, objectIndex: Int): T {
        @Suppress("UNCHECKED_CAST")
        return nativeUnmarshallObject(nativeHandle, cls.name, marshaller.nativeHandle, objectIndex) as T
    }

    override fun <T> setActiveSchemaOfClassToMarshaller(cls: Class<T>, marshaller: ValdiMarshaller) {
        nativeSetActiveSchema(nativeHandle, cls.name, marshaller.nativeHandle)
    }

    override fun getEnumStringValue(cls: Class<*>, value: Enum<*>): String {
        val outValue = nativeGetEnumValue(nativeHandle, cls.name, value)
        if (outValue is String) {
            return outValue
        }
        throw ValdiException("Enum ${cls.name} is not a string enum")
    }

    override fun getEnumIntValue(cls: Class<*>, value: Enum<*>): Int {
        val outValue = nativeGetEnumValue(nativeHandle, cls.name, value)
        if (outValue is Int) {
            return outValue
        }
        throw ValdiException("Enum ${cls.name} is not a int enum")
    }

    override fun objectEquals(cls: Class<*>, left: Any, right: Any): Boolean {
        return classDelegateManager.getClassDelegate(cls).objectEquals(left, right)
    }

    override fun <T: Any> copyObject(cls: Class<*>, obj: T): T {
        @Suppress("UNCHECKED_CAST")
        return classDelegateManager.getClassDelegate(cls).copyObject(obj) as T
    }

    override fun disposeObject(cls: Class<*>, obj: Any) {
        classDelegateManager.getClassDelegate(cls).disposeObject(obj)
   }

    companion object {
        @JvmStatic
        private external fun nativeCreate(): Long
        @JvmStatic
        private external fun nativeDestroy(ptr: Long)
        @JvmStatic
        private external fun nativeSetDescriptorClosureEnabled(ptr: Long, enabled: Boolean)
        // blob is a direct ByteBuffer, but the param is typed Any so the JNI descriptor is
        // (JLjava/lang/Object;)V — matching fbjni's makeNativeMethod, which derives Ljava/lang/Object;
        // from the C++ jobject arg. Typing it ByteBuffer here makes registerNatives fail to bind.
        @JvmStatic
        private external fun nativeRegisterDescriptorBlob(ptr: Long, blob: Any)
        @JvmStatic
        private external fun nativeSetLazyClassBindingEnabled(ptr: Long, enabled: Boolean)
        @JvmStatic
        private external fun nativeSetLazyClassBindingValidationEnabled(ptr: Long, enabled: Boolean)
        @JvmStatic
        private external fun nativeBindClass(ptr: Long, className: String)
        @JvmStatic
        private external fun nativeBindAllDescriptorClasses(ptr: Long): Int
        @JvmStatic
        private external fun nativeSetLazyFunctionReturnMarshallerEnabled(ptr: Long, enabled: Boolean)
        @JvmStatic
        private external fun nativeMarshallObject(ptr: Long,
                                                  className: String,
                                                  marshallerHandle: Long,
                                                  obj: Any): Int

        @JvmStatic
        private external fun nativeMarshallObjectAsMap(ptr: Long,
                                                       className: String,
                                                       obj: Any): Any

        @JvmStatic
        private external fun nativeUnmarshallObject(ptr: Long,
                                                    className: String,
                                                    marshallerHandle: Long,
                                                    objectIndex: Int): Any?

        @JvmStatic
        private external fun nativeSetActiveSchema(ptr: Long,
                                                   className: String,
                                                   marshallerHandle: Long)

        @JvmStatic
        private external fun nativeGetEnumValue(ptr: Long,
                                                className: String,
                                                value: Any): Any
    }

}
