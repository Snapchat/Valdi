package com.snap.valdi.schema

/**
 * Compiler-generated list of the marshaller descriptors of one bundle's types. The class names it
 * carries are string literals, so collecting them loads none of the described classes.
 */
interface ValdiDescriptorProvider {
    fun collect(out: MutableList<ValdiDescriptorData>)
}
