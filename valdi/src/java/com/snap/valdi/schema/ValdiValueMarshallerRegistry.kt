package com.snap.valdi.schema

import com.snap.valdi.utils.ValdiJNI
import com.snap.valdi.utils.ValdiMarshaller
import java.nio.ByteBuffer

typealias ValdiSchemaIdentifier = Int
interface ValdiValueMarshallerRegistry {

    fun marshallObject(cls: Class<*>, marshaller: ValdiMarshaller, obj: Any): Int
    fun marshallObjectAsMap(cls: Class<*>, obj: Any): Map<String, Any?>
    fun <T> unmarshallObject(cls: Class<T>, marshaller: ValdiMarshaller, objectIndex: Int): T
    fun <T> setActiveSchemaOfClassToMarshaller(cls: Class<T>, marshaller: ValdiMarshaller)
    fun getEnumStringValue(cls: Class<*>, value: Enum<*>): String
    fun getEnumIntValue(cls: Class<*>, value: Enum<*>): Int
    fun objectEquals(cls: Class<*>, left: Any, right: Any): Boolean

    fun <T: Any> copyObject(cls: Class<*>, obj: T): T

    fun disposeObject(cls: Class<*>, obj: Any)

    /**
     * Enables the batched descriptor-closure fast path in the native registry (default off). Gated by
     * a tweak and set once at startup; a no-op for backends that don't implement the optimization.
     */
    fun setDescriptorClosureEnabled(enabled: Boolean) {}

    /**
     * Enables lazy resolution of function synchronous-value return marshallers in the native registry
     * (default off): the return-type marshaller and its type closure are resolved on first call instead
     * of at root-create, keeping them off the startup critical path. Gated by a tweak and set once at startup;
     * a no-op for backends that don't implement the optimization.
     */
    fun setLazyFunctionReturnMarshallerEnabled(enabled: Boolean) {}

    /**
     * Enables lazy JVM class binding in the native registry (default off). Marshaller resolution reads
     * descriptors from the compiler-emitted per-bundle holders (see [ValdiDescriptorProvider]) instead
     * of loading each class to read its annotation. Gated by a tweak and set once at startup, before any
     * marshaller is built; a no-op for backends that don't implement the optimization.
     */
    fun setLazyClassBindingEnabled(enabled: Boolean) {}

    /** Whether [setLazyClassBindingEnabled] turned lazy class binding on. */
    val isLazyClassBindingEnabled: Boolean
        get() = false

    /**
     * With lazy class binding on, binds each delegate as soon as it is created, so a descriptor that
     * doesn't match its class (e.g. a member R8 renamed) fails at resolve time as eager binding does.
     * Meant for debug and internal builds. Set once at startup, before [setLazyClassBindingEnabled].
     */
    fun setLazyClassBindingValidationEnabled(enabled: Boolean) {}

    /**
     * Resolves [cls]'s marshaller and binds its JVM class and members now, so the first conversion
     * doesn't pay for it. For preloading off the critical path; a no-op without lazy class binding.
     */
    fun bindClass(cls: Class<*>) {}

    /**
     * Binds every class the registry holds a descriptor for, aborting on the first mismatch. Returns
     * how many were bound. For tests that validate the compiler-emitted descriptors.
     */
    fun bindAllDescriptorClasses(): Int = 0

    /**
     * Registers a precomputed descriptor blob (getDescriptorClosure wire format) into the native
     * registry so its classes resolve without Java annotation reflection. Ignored unless lazy class
     * binding is enabled. No-op for backends that don't implement the optimization.
     */
    fun registerDescriptorBlob(blob: ByteBuffer) {}


    companion object {
        @JvmStatic
        val shared: ValdiValueMarshallerRegistry = if (ValdiJNI.available) {
            ValdiValueMarshallerRegistryCpp()
        } else {
            ValdiValueMarshallerRegistryJava()
        }
    }

}
