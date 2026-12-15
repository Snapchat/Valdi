//
//  ValdiMarshallableObjectDescriptorJavaClass.hpp
//  valdi-android
//
//  Created by Simon Corsin on 2/22/23.
//

#pragma once

#include "valdi_core/jni/JavaClass.hpp"
#include "valdi_core/jni/JavaField.hpp"
#include "valdi_core/jni/JavaMethod.hpp"

namespace ValdiAndroid {

struct ValdiMarshallableObjectDescriptorJavaClass {
    JavaClass cls;
    AnyJavaMethod getDescriptorForClassMethod;
    // Batched fetch: returns the requested class + its transitive reference closure packed into one
    // direct java.nio.ByteBuffer (see ValdiMarshallableObjectDescriptor.getDescriptorClosure).
    AnyJavaMethod getDescriptorClosureMethod;
    // Packs the descriptors of the bundle that generated a class, from its compiler-emitted holder
    // (see ValdiMarshallableObjectDescriptor.getBundleDescriptorsForClassName). Returns a ByteBuffer or null.
    AnyJavaMethod getBundleDescriptorsForClassNameMethod;
    AnyJavaMethod objectImplementsMethodMethod;
    AnyJavaField typeField;
    AnyJavaField schemaField;
    AnyJavaField proxyClassField;
    AnyJavaField typeReferencesField;
    AnyJavaField propertyReplacementsField;

    static const ValdiMarshallableObjectDescriptorJavaClass& get();

private:
    explicit ValdiMarshallableObjectDescriptorJavaClass(JavaClass&& cls);
    static ValdiMarshallableObjectDescriptorJavaClass make();
};

} // namespace ValdiAndroid
