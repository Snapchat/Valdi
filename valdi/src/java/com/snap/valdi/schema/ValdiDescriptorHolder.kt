package com.snap.valdi.schema

import kotlin.reflect.KClass

/**
 * Points a compiler-generated marshallable type at its bundle's descriptor holder, the generated
 * [ValdiDescriptorProvider] that lists the marshaller descriptor of every type in the bundle.
 *
 * Kept separate from the schema annotations on purpose: reading it does not materialize their
 * `typeReferences` arrays, which would load every referenced class.
 */
@Retention(AnnotationRetention.RUNTIME)
@Target(AnnotationTarget.CLASS)
annotation class ValdiDescriptorHolder(val value: KClass<out ValdiDescriptorProvider>)
