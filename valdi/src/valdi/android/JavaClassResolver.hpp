//
//  JavaClassResolver.hpp
//  valdi-android
//

#pragma once

#include "valdi_core/cpp/Utils/StringBox.hpp"
#include "valdi_core/jni/JavaClass.hpp"

namespace ValdiAndroid {

/**
 Captures the app ClassLoader used by resolveMarshallableClassOrAbort. Must be called from a thread
 created by the JVM (or one with the app ClassLoader in context), before any lazy binding.
 */
void cacheMarshallableClassLoader();

/**
 Resolves a marshallable class from its Class.getName() name, aborting if it does not exist.

 Tries FindClass first, then the cached app ClassLoader: on a thread that native code attached itself,
 FindClass resolves through the system ClassLoader, which can't see app classes. Lazy binding moves
 class lookups onto marshall paths, which may run on such threads.
 */
JavaClass resolveMarshallableClassOrAbort(const Valdi::StringBox& className);

} // namespace ValdiAndroid
