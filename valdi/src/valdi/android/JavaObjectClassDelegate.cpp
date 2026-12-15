//
//  JavaObjectClassDelegate.cpp
//  valdi-android
//
//  Created by Simon Corsin on 2/17/23.
//

#include "valdi/android/JavaObjectClassDelegate.hpp"
#include "valdi/android/JavaClassResolver.hpp"

namespace ValdiAndroid {

JavaObjectClassDelegate::JavaObjectClassDelegate(Valdi::ValueSchemaRegistrySchemaIdentifier identifier,
                                                 const Valdi::StringBox& className,
                                                 const Valdi::Ref<Valdi::ClassSchema>& schema,
                                                 FieldNameMap fieldMap,
                                                 std::unique_ptr<JavaObjectClassBinding> binding)
    : JavaClassDelegate(identifier, className),
      _classSchema(schema),
      _fieldMap(std::move(fieldMap)),
      _binding(std::move(binding)) {}

JavaObjectClassDelegate::~JavaObjectClassDelegate() = default;

std::unique_ptr<JavaObjectClassBinding> JavaObjectClassDelegate::bind(JavaClass cls,
                                                                      const Valdi::ClassSchema& schema,
                                                                      const FieldNameMap& fieldMap) {
    auto binding = std::make_unique<JavaObjectClassBinding>();

    std::vector<Valdi::ValueSchema> constructorParameterTypes;
    constructorParameterTypes.reserve(schema.getPropertiesSize());
    for (const auto& property : schema) {
        constructorParameterTypes.emplace_back(property.schema);
    }
    binding->constructor = cls.getConstructor(constructorParameterTypes.data(), constructorParameterTypes.size(), true);

    // Disabled in production to avoid per-member trace overhead (fires once per property of every
    // marshalled class). Uncomment for local profiling of JNI member binding.
    // VALDI_TRACE_META("Valdi.bindClassMembers", className);
    binding->fields.reserve(schema.getPropertiesSize());
    size_t propertyIndex = 0;
    for (const auto& property : schema) {
        auto fieldName = fieldMap.getFieldName(propertyIndex, property.name, FieldNameMap::FieldType::Class);
        binding->fields.emplace_back(cls.getField(fieldName.getCStr(), property.schema, true));
        propertyIndex++;
    }

    binding->cls = std::move(cls);
    return binding;
}

const JavaObjectClassBinding& JavaObjectClassDelegate::getBinding() {
    return *_binding.getOrBind([this]() {
        VALDI_LOG_DELEGATE_BIND(getClassName());
        return bind(resolveMarshallableClassOrAbort(getClassName()), *_classSchema, _fieldMap);
    });
}

void JavaObjectClassDelegate::ensureBound() {
    getBinding();
}

JavaValue JavaObjectClassDelegate::newObject(const JavaValue* propertyValues,
                                             Valdi::ExceptionTracker& exceptionTracker) {
    VALDI_RECORD_DELEGATE_USE(*this, JavaClassDelegateUse::Unmarshall, "newObject");
    const auto& binding = getBinding();
    return JavaValue::makeObject(
        binding.cls.newObjectUntyped(binding.constructor, propertyValues, binding.fields.size()));
}

JavaValue JavaObjectClassDelegate::getProperty(const JavaValue& object,
                                               size_t propertyIndex,
                                               Valdi::ExceptionTracker& exceptionTracker) {
    VALDI_RECORD_DELEGATE_USE(*this, JavaClassDelegateUse::Marshall, "getProperty");
    return getBinding().fields[propertyIndex].getFieldValue(object.getObject());
}

Valdi::Ref<Valdi::ValueTypedProxyObject> JavaObjectClassDelegate::newProxy(
    const JavaValue& object,
    const Valdi::Ref<Valdi::ValueTypedObject>& typedObject,
    Valdi::ExceptionTracker& exceptionTracker) {
    // Only implemented in JavaInterfaceClassDelegate. We don't make proxy for non interface classes.
    return nullptr;
}

} // namespace ValdiAndroid
