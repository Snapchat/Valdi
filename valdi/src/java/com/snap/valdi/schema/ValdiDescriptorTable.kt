package com.snap.valdi.schema

/**
 * Decodes the table form of a compiler-emitted descriptor holder into [ValdiDescriptorData]. Each entry
 * is one [add] call; its proxy class and type references are indexes into [names], the holder chunk's
 * own table of class names (string literals that R8 rewrites through `-adaptclassstrings`).
 */
class ValdiDescriptorTable(
    private val names: Array<String>,
    private val out: MutableList<ValdiDescriptorData>,
) {
    /**
     * @param proxyIndex index of the proxy class in [names], or -1.
     * @param typeReferences comma-separated indexes into [names], or empty.
     */
    fun add(className: String, type: Int, schema: String, propertyReplacements: String, proxyIndex: Int, typeReferences: String) {
        out.add(
            ValdiDescriptorData(
                className,
                type,
                schema,
                propertyReplacements,
                if (proxyIndex < 0) "" else names[proxyIndex],
                resolveTypeReferences(typeReferences),
            )
        )
    }

    // Runs while the first marshaller of a bundle resolves, so it avoids split() and its substrings.
    private fun resolveTypeReferences(typeReferences: String): List<String> {
        if (typeReferences.isEmpty()) {
            return emptyList()
        }
        val result = ArrayList<String>(typeReferences.length / 2 + 1)
        var index = 0
        for (c in typeReferences) {
            if (c == ',') {
                result.add(names[index])
                index = 0
            } else {
                index = index * 10 + (c - '0')
            }
        }
        result.add(names[index])
        return result
    }
}
