package com.snap.valdi.schema

import androidx.annotation.Keep

/**
 * Precomputed marshaller descriptor for one class, emitted by the Valdi compiler into its bundle's
 * [ValdiDescriptorProvider]: the same data otherwise read via reflection from the class's @ValdiClass /
 * @ValdiInterface / @ValdiEnum / @ValdiFunctionClass annotation.
 * [ValdiMarshallableObjectDescriptor.packDescriptors] serializes these into the descriptor-closure wire
 * format for the native registry, so resolving these classes needs neither reflection nor class loading.
 *
 * @param className fully-qualified JVM class name (dotted, matches Class.getName()).
 * @param type one of ValdiMarshallableObjectDescriptor.TYPE_CLASS / TYPE_INTERFACE / TYPE_STRING_ENUM /
 *   TYPE_INT_ENUM / TYPE_UNTYPED.
 * @param schema the schema string (same syntax the annotation carries).
 * @param propertyReplacements the property-replacement string, or empty if none.
 * @param proxyClassName fully-qualified proxy class name for interfaces, or empty otherwise.
 * @param typeReferenceNames fully-qualified JVM names of referenced marshallable types.
 */
@Keep
data class ValdiDescriptorData(
    val className: String,
    val type: Int,
    val schema: String,
    val propertyReplacements: String,
    val proxyClassName: String,
    val typeReferenceNames: List<String>,
)
