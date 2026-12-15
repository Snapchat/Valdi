//
//  JavaInterfaceClassDelegate.cpp
//  valdi-android
//
//  Created by Simon Corsin on 2/17/23.
//

#include "valdi/android/JavaInterfaceClassDelegate.hpp"
#include "valdi/android/JavaClassResolver.hpp"
#include "valdi/android/ValdiMarshallableObjectDescriptorJavaClass.hpp"
#include "valdi_core/jni/IndirectJavaGlobalRef.hpp"
#include "valdi_core/jni/JavaUtils.hpp"

namespace ValdiAndroid {

JavaInterfaceClassDelegate::JavaInterfaceClassDelegate(Valdi::ValueSchemaRegistrySchemaIdentifier identifier,
                                                       const Valdi::StringBox& className,
                                                       const Valdi::StringBox& proxyClassName,
                                                       const Valdi::Ref<Valdi::ClassSchema>& schema,
                                                       FieldNameMap fieldMap,
                                                       std::unique_ptr<JavaInterfaceClassBinding> binding,
                                                       std::unique_ptr<JavaInterfaceProxyBinding> proxyBinding)
    : JavaClassDelegate(identifier, className),
      _proxyClassName(proxyClassName),
      _classSchema(schema),
      _fieldMap(std::move(fieldMap)),
      _binding(std::move(binding)),
      _proxyBinding(std::move(proxyBinding)) {}

JavaInterfaceClassDelegate::~JavaInterfaceClassDelegate() = default;

std::unique_ptr<JavaInterfaceClassBinding> JavaInterfaceClassDelegate::bind(JavaClass interfaceClass,
                                                                            const Valdi::ClassSchema& schema,
                                                                            const FieldNameMap& fieldMap) {
    auto binding = std::make_unique<JavaInterfaceClassBinding>();
    binding->methods.resize(schema.getPropertiesSize());

    // Disabled in production to avoid per-member trace overhead (fires once per method of every
    // marshalled interface). Uncomment for local profiling of JNI member binding.
    // VALDI_TRACE_META("Valdi.bindClassMembers", className);
    size_t methodIndex = 0;
    for (const auto& property : schema) {
        const auto& propertyType = property.schema;
        auto& entry = binding->methods[methodIndex];
        entry.isOptional = propertyType.isOptional();

        if (propertyType.isFunction()) {
            auto methodName =
                fieldMap.getFieldName(methodIndex, property.name, FieldNameMap::FieldType::InterfaceMethod);
            entry.method = interfaceClass.getMethod(methodName.getCStr(), *propertyType.getFunction(), true);
            entry.isPropertyLike = false;
            if (entry.isOptional) {
                auto javaMethod = entry.method.toReflectedMethod(interfaceClass.getClass(), false);
                entry.javaMethodRef = IndirectJavaGlobalRef::make(javaMethod.get(), "Optional Java Method");
            }
        } else {
            auto methodName =
                fieldMap.getFieldName(methodIndex, property.name, FieldNameMap::FieldType::InterfaceProperty);
            entry.method = interfaceClass.getMethod(methodName.getCStr(), propertyType, nullptr, 0, true);
            entry.isPropertyLike = true;
        }

        methodIndex++;
    }

    binding->interfaceClass = std::move(interfaceClass);
    return binding;
}

std::unique_ptr<JavaInterfaceProxyBinding> JavaInterfaceClassDelegate::bindProxy(JavaClass proxyClass,
                                                                                 const Valdi::ClassSchema& schema) {
    auto binding = std::make_unique<JavaInterfaceProxyBinding>();

    std::vector<Valdi::ValueSchema> constructorParameterTypes;
    constructorParameterTypes.reserve(schema.getPropertiesSize());
    for (const auto& property : schema) {
        constructorParameterTypes.emplace_back(property.schema);
    }
    binding->constructor =
        proxyClass.getConstructor(constructorParameterTypes.data(), constructorParameterTypes.size(), true);
    binding->proxyClass = std::move(proxyClass);
    return binding;
}

const JavaInterfaceClassBinding& JavaInterfaceClassDelegate::getBinding() {
    return *_binding.getOrBind([this]() {
        VALDI_LOG_DELEGATE_BIND(getClassName());
        return bind(resolveMarshallableClassOrAbort(getClassName()), *_classSchema, _fieldMap);
    });
}

const JavaInterfaceProxyBinding& JavaInterfaceClassDelegate::getProxyBinding() {
    return *_proxyBinding.getOrBind([this]() {
        VALDI_LOG_DELEGATE_BIND(_proxyClassName);
        return bindProxy(resolveMarshallableClassOrAbort(_proxyClassName), *_classSchema);
    });
}

void JavaInterfaceClassDelegate::ensureBound() {
    getBinding();
    getProxyBinding();
}

JavaValue JavaInterfaceClassDelegate::newObject(const JavaValue* propertyValues,
                                                Valdi::ExceptionTracker& exceptionTracker) {
    VALDI_RECORD_DELEGATE_USE(*this, JavaClassDelegateUse::Unmarshall, "newObject");
    VALDI_RECORD_DELEGATE_USE(*this, JavaClassDelegateUse::ProxyClass, "newObject");
    const auto& proxyBinding = getProxyBinding();
    return JavaValue::makeObject(proxyBinding.proxyClass.newObjectUntyped(
        proxyBinding.constructor, propertyValues, _classSchema->getPropertiesSize()));
}

bool JavaInterfaceClassDelegate::objectImplementsMethod(const JavaValue& object,
                                                        const IndirectJavaGlobalRef& method) const {
    auto reflectedMethod = method.get();
    std::initializer_list<JavaValue> parameters = {JavaValue::unsafeMakeObject(object.getObject()),
                                                   JavaValue::unsafeMakeObject(reflectedMethod.get())};
    const auto& objectDescriptorClass = ValdiMarshallableObjectDescriptorJavaClass::get();

    return objectDescriptorClass.objectImplementsMethodMethod
               .call(objectDescriptorClass.cls.getClass(), parameters.size(), parameters.begin())
               .getBoolean() != 0;
}

JavaValue JavaInterfaceClassDelegate::getProperty(const JavaValue& object,
                                                  size_t propertyIndex,
                                                  Valdi::ExceptionTracker& exceptionTracker) {
    VALDI_RECORD_DELEGATE_USE(*this, JavaClassDelegateUse::Marshall, "getProperty");
    const auto& method = getBinding().methods[propertyIndex];

    if (method.isPropertyLike) {
        return method.method.call(object.getObject(), 0, nullptr);
    } else {
        if (method.isOptional && !objectImplementsMethod(object, method.javaMethodRef)) {
            return JavaValue::makePointer(nullptr);
        }

        // We pass the AnyJavaMethod pointer when resolving interface properties.
        // It will be unwrapped by JavaMethodClassDelegate
        return JavaValue::makePointer(const_cast<JavaInterfaceClassDelegateMethod*>(&method));
    }
}

Valdi::Ref<Valdi::ValueTypedProxyObject> JavaInterfaceClassDelegate::newProxy(
    const JavaValue& object,
    const Valdi::Ref<Valdi::ValueTypedObject>& typedObject,
    Valdi::ExceptionTracker& exceptionTracker) {
    VALDI_RECORD_DELEGATE_USE(*this, JavaClassDelegateUse::Marshall, "newProxy");
    return newJavaProxy(object.getObject(), typedObject);
}

} // namespace ValdiAndroid
