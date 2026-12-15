//
//  JavaInterfaceClassDelegate.hpp
//  valdi-android
//
//  Created by Simon Corsin on 2/17/23.
//

#pragma once

#include "valdi/android/AndroidValueMarshallerRegistry.hpp"
#include "valdi/android/JavaClassDelegate.hpp"
#include "valdi/android/LazyJavaBinding.hpp"
#include "valdi_core/jni/IndirectJavaGlobalRef.hpp"
#include <memory>
#include <vector>

namespace ValdiAndroid {

struct JavaInterfaceClassDelegateMethod {
    AnyJavaMethod method;
    // Will only be set for optional methods
    IndirectJavaGlobalRef javaMethodRef;
    bool isOptional = false;
    // Whether the method should be treated like a property
    bool isPropertyLike = false;
};

struct JavaInterfaceClassBinding {
    JavaClass interfaceClass;
    std::vector<JavaInterfaceClassDelegateMethod> methods;
};

// The generated _Proxy class implementing the interface, used only to create objects from JS values.
struct JavaInterfaceProxyBinding {
    JavaClass proxyClass;
    JavaMethodBase constructor;
};

/**
 Concrete implementation of JavaClassDelegate which integrates the PlatformObjectClassDelegate API.
 Allows the ValueMarshallerRegistry to create and retrieve properties from Java objects.
 */
class JavaInterfaceClassDelegate : public Valdi::PlatformObjectClassDelegate<JavaValue>, public JavaClassDelegate {
public:
    /**
     Creates a delegate whose interface and proxy classes are each bound on first use. Pass bindings to
     create it bound.
     */
    JavaInterfaceClassDelegate(Valdi::ValueSchemaRegistrySchemaIdentifier identifier,
                               const Valdi::StringBox& className,
                               const Valdi::StringBox& proxyClassName,
                               const Valdi::Ref<Valdi::ClassSchema>& schema,
                               FieldNameMap fieldMap,
                               std::unique_ptr<JavaInterfaceClassBinding> binding,
                               std::unique_ptr<JavaInterfaceProxyBinding> proxyBinding);
    ~JavaInterfaceClassDelegate() override;

    JavaValue newObject(const JavaValue* propertyValues, Valdi::ExceptionTracker& exceptionTracker) final;

    JavaValue getProperty(const JavaValue& object,
                          size_t propertyIndex,
                          Valdi::ExceptionTracker& exceptionTracker) final;

    Valdi::Ref<Valdi::ValueTypedProxyObject> newProxy(const JavaValue& object,
                                                      const Valdi::Ref<Valdi::ValueTypedObject>& typedObject,
                                                      Valdi::ExceptionTracker& exceptionTracker) final;

    void ensureBound() final;

    static std::unique_ptr<JavaInterfaceClassBinding> bind(JavaClass interfaceClass,
                                                           const Valdi::ClassSchema& schema,
                                                           const FieldNameMap& fieldMap);
    static std::unique_ptr<JavaInterfaceProxyBinding> bindProxy(JavaClass proxyClass, const Valdi::ClassSchema& schema);

private:
    Valdi::StringBox _proxyClassName;
    Valdi::Ref<Valdi::ClassSchema> _classSchema;
    FieldNameMap _fieldMap;
    LazyJavaBinding<JavaInterfaceClassBinding> _binding;
    LazyJavaBinding<JavaInterfaceProxyBinding> _proxyBinding;

    const JavaInterfaceClassBinding& getBinding();
    const JavaInterfaceProxyBinding& getProxyBinding();

    bool objectImplementsMethod(const JavaValue& object, const IndirectJavaGlobalRef& method) const;
};

} // namespace ValdiAndroid
