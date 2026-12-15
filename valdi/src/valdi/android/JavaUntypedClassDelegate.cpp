//
//  JavaUntypedClassDelegate.cpp
//  valdi-android
//
//  Created by Simon Corsin on 3/7/23.
//

#include "valdi/android/JavaUntypedClassDelegate.hpp"

namespace ValdiAndroid {

JavaUntypedClassDelegate::JavaUntypedClassDelegate(Valdi::ValueSchemaRegistrySchemaIdentifier identifier,
                                                   const Valdi::StringBox& className)
    : JavaClassDelegate(identifier, className) {}

JavaUntypedClassDelegate::~JavaUntypedClassDelegate() = default;

void JavaUntypedClassDelegate::ensureBound() {}

} // namespace ValdiAndroid
