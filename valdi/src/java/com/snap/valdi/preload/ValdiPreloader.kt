package com.snap.valdi.preload

import com.snap.valdi.ValdiRuntimeManager
import com.snap.valdi.IValdiRuntime
import com.snap.valdi.exceptions.ValdiException
import com.snap.valdi.schema.ValdiClass
import com.snap.valdi.schema.ValdiEnum
import com.snap.valdi.schema.ValdiFunctionClass
import com.snap.valdi.schema.ValdiInterface
import com.snap.valdi.schema.ValdiValueMarshallerRegistry
import com.snap.valdi.logger.Logger
import com.snap.valdi.utils.ValdiMarshallable
import com.snap.valdi.utils.ValdiMarshaller
import com.snap.valdi.utils.trace
import com.snap.valdi.utils.warn
import com.snap.valdi.views.ValdiGeneratedRootView
import kotlin.reflect.KClass

/**
 * The Preloader provides some APIs to preload modules within the Valdi Runtime
 * so that they can evaluate faster later on.
 */
class ValdiPreloader(
    private val runtime: IValdiRuntime,
    private val logger: Logger? = null,
) {

    /**
    Preload the module given as an absolute path (e.g. 'valdi_core/src/Renderer').
    When maxDepth is more than 1, the preload will apply recursively to modules that the given
    modulePath imports, up until the given depth.
     */
    fun preloadModule(modulePath: String, maxDepth: Int) {
        runtime.getJSRuntime("preloadModule($modulePath)") { it.preloadModule(modulePath, maxDepth) }
    }

    /**
    Preload the module given as a component path (e.g. 'MyClass@my_module/src/MyClass').
    When maxDepth is more than 1, the preload will apply recursively to modules that the given
    modulePath imports, up until the given depth.
     */
    fun preloadModuleFromComponentPath(componentPath: String) {
        val separator = componentPath.indexOf('@')
        if (separator < 0) {
            throw ValdiException("'${componentPath}' is not a componentPath")
        }

        preloadModule(componentPath.substring(separator + 1), 1)
    }

    /**
     * Preload the ValueMarshaller for the given class in a worker thread.
     */
    fun <T> preloadMarshaller(cls: Class<T>) {
        if (!ValdiMarshallable::class.java.isAssignableFrom(cls)) {
            return
        }

        runtime.getManager {
            it.enqueueWorkerTask(Runnable {
                ValdiMarshaller.use { marshaller ->
                    // This will force load the Java ValueMarshaller
                    ValdiValueMarshallerRegistry.shared.setActiveSchemaOfClassToMarshaller(cls, marshaller)
                }
            })
        }
    }

    /**
     * Preload the ValueMarshallers for the given root classes and all their transitive type
     * references in a single worker thread task. This walks the type graph via
     * @ValdiClass / @ValdiInterface / @ValdiFunctionClass annotation typeReferences and eagerly
     * registers every discovered marshallable class so that setupRootComponent finds them
     * already cached.
     */
    fun preloadMarshallerTransitive(vararg rootClasses: Class<*>) {
        runtime.getManager { manager ->
            manager.enqueueWorkerTask(Runnable {
                trace({ "Valdi.preloadMarshallerTransitive" }) {
                    val visited = mutableSetOf<String>()
                    val queue = ArrayDeque<Class<*>>()
                    rootClasses.forEach { queue.add(it) }
                    // Checked once so that with lazy binding off (the A/B control) the walk is the same as before.
                    val lazyClassBinding = ValdiValueMarshallerRegistry.shared.isLazyClassBindingEnabled

                    ValdiMarshaller.use { marshaller ->
                        while (queue.isNotEmpty()) {
                            val cls = queue.removeAt(0)
                            if (cls.name in visited) continue
                            visited.add(cls.name)

                            if (!ValdiMarshallable::class.java.isAssignableFrom(cls)) {
                                // Enums and function classes aren't ValdiMarshallable, but with lazy class
                                // binding they still have a JVM class to bind ahead of first use.
                                if (lazyClassBinding) {
                                    if (cls.isEnum && cls.isAnnotationPresent(ValdiEnum::class.java)) {
                                        bindClassOnly(cls)
                                    } else if (cls.isAnnotationPresent(ValdiFunctionClass::class.java)) {
                                        bindClassOnly(cls)
                                        enqueueTypeReferences(cls, visited, queue)
                                    }
                                }
                                continue
                            }

                            try {
                                ValdiValueMarshallerRegistry.shared
                                    .setActiveSchemaOfClassToMarshaller(cls, marshaller)
                                if (lazyClassBinding) {
                                    // Resolving the schema leaves the JVM class unbound; bind it here so the
                                    // first conversion at use time doesn't pay for it.
                                    ValdiValueMarshallerRegistry.shared.bindClass(cls)
                                }
                            } catch (e: Exception) {
                                // Registration failed; continue traversal to discover
                                // transitive type references regardless.
                                logger?.warn("preloadMarshallerTransitive: failed to register ${cls.name}: ${e.message}")
                            }

                            enqueueTypeReferences(cls, visited, queue)
                        }
                    }
                }
            })
        }
    }

    private fun enqueueTypeReferences(cls: Class<*>, visited: Set<String>, queue: ArrayDeque<Class<*>>) {
        getAnnotationTypeReferences(cls).forEach { refClass ->
            if (refClass.java.name !in visited) {
                queue.add(refClass.java)
            }
        }
    }

    private fun bindClassOnly(cls: Class<*>) {
        try {
            ValdiValueMarshallerRegistry.shared.bindClass(cls)
        } catch (e: Exception) {
            logger?.warn("preloadMarshallerTransitive: failed to bind ${cls.name}: ${e.message}")
        }
    }

    companion object {

        /**
         * Read the typeReferences array from whichever Valdi annotation is present on [cls].
         * Returns an empty array if the class has no recognised Valdi annotation.
         */
        private fun getAnnotationTypeReferences(cls: Class<*>): Array<out KClass<*>> {
            return cls.getAnnotation(ValdiClass::class.java)?.typeReferences
                ?: cls.getAnnotation(ValdiInterface::class.java)?.typeReferences
                ?: cls.getAnnotation(ValdiFunctionClass::class.java)?.typeReferences
                ?: emptyArray()
        }

        /**
         * Preload the given root view class into the given runtime.
         * The JS modules that this module is using will be preloaded with a depth of 1,
         * meaning the imports that the root component is making will be eagerly loaded but not
         * the recursive imports from it. The value marshaller for the view model and component context
         * will be prepared.
         */
        @JvmStatic
        inline fun <T: ValdiGeneratedRootView<ViewModelType, ComponentContextType>,
                reified ViewModelType,
                reified ComponentContextType>
                preloadRootView(runtime: IValdiRuntime, componentPath: String, rootViewClass: Class<T>) {
            val preloader = ValdiPreloader(runtime)
            preloader.preloadModuleFromComponentPath(componentPath)
            preloader.preloadMarshaller(ViewModelType::class.java)
            preloader.preloadMarshaller(ComponentContextType::class.java)
        }

        /**
         * Preload the given root view class into all the main runtimes that are currently live.
         * The JS modules that this module is using will be preloaded with a depth of 1,
         * meaning the imports that the root component is making will be eagerly loaded but not
         * the recursive imports from it. The value marshaller for the view model and component context
         * will be prepared.
         */
        @JvmStatic
        inline fun <T: ValdiGeneratedRootView<ViewModelType, ComponentContextType>,
                reified ViewModelType,
                reified ComponentContextType>
                preloadRootView(componentPath: String, rootViewClass: Class<T>) {
            ValdiRuntimeManager.allRuntimes().forEach {
                if (it.isMain) {
                    preloadRootView(it, componentPath, rootViewClass)
                }
            }
        }
    }
}
