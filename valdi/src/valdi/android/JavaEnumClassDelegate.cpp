//
//  JavaEnumClassDelegate.cpp
//  valdi-android
//
//  Created by Simon Corsin on 2/15/23.
//

#include "valdi/android/JavaEnumClassDelegate.hpp"
#include "valdi/android/JavaClassResolver.hpp"

namespace ValdiAndroid {

JavaEnumClassDelegate::JavaEnumClassDelegate(Valdi::ValueSchemaRegistrySchemaIdentifier identifier,
                                             const Valdi::StringBox& className,
                                             const Valdi::Ref<Valdi::EnumSchema>& enumSchema,
                                             FieldNameMap fieldMap,
                                             std::unique_ptr<JavaEnumClassBinding> binding)
    : JavaClassDelegate(identifier, className),
      _enumSchema(enumSchema),
      _fieldMap(std::move(fieldMap)),
      _binding(std::move(binding)) {}

JavaEnumClassDelegate::~JavaEnumClassDelegate() = default;

std::unique_ptr<JavaEnumClassBinding> JavaEnumClassDelegate::bind(JavaClass cls,
                                                                  const Valdi::StringBox& className,
                                                                  const Valdi::EnumSchema& enumSchema,
                                                                  const FieldNameMap& fieldMap) {
    auto binding = std::make_unique<JavaEnumClassBinding>();
    auto enumTypeReference = Valdi::ValueSchema::typeReference(Valdi::ValueSchemaTypeReference::named(className));

    binding->cases.reserve(enumSchema.getCasesSize());
    size_t enumIndex = 0;
    for (const auto& enumCase : enumSchema) {
        auto enumName = fieldMap.getFieldName(enumIndex, enumCase.name, FieldNameMap::FieldType::EnumCaseValue);
        auto enumField = cls.getStaticField(enumName.getCStr(), enumTypeReference, true);
        auto enumValue = enumField.getFieldValue(reinterpret_cast<jobject>(cls.getClass()));
        binding->cases.emplace_back(IndirectJavaGlobalRef::make(enumValue.getObject(), "EnumValue"));
        enumIndex++;
    }

    binding->cls = std::move(cls);
    return binding;
}

const JavaEnumClassBinding& JavaEnumClassDelegate::getBinding() {
    return *_binding.getOrBind([this]() {
        VALDI_LOG_DELEGATE_BIND(getClassName());
        return bind(resolveMarshallableClassOrAbort(getClassName()), getClassName(), *_enumSchema, _fieldMap);
    });
}

void JavaEnumClassDelegate::ensureBound() {
    getBinding();
}

JavaValue JavaEnumClassDelegate::newEnum(size_t enumCaseIndex,
                                         bool /*asBoxed*/,
                                         Valdi::ExceptionTracker& /*exceptionTracker*/) {
    VALDI_RECORD_DELEGATE_USE(*this, JavaClassDelegateUse::Unmarshall, "newEnum");
    return JavaValue::makeObject(getBinding().cases[enumCaseIndex].get());
}

Valdi::Value JavaEnumClassDelegate::enumCaseToValue(const JavaValue& enumeration,
                                                    bool /*isBoxed*/,
                                                    Valdi::ExceptionTracker& exceptionTracker) {
    VALDI_RECORD_DELEGATE_USE(*this, JavaClassDelegateUse::Marshall, "enumCaseToValue");
    const auto& binding = getBinding();
    auto* jEnumeration = enumeration.getObject();
    size_t index = 0;
    for (const auto& enumCase : *_enumSchema) {
        auto javaEnumCase = binding.cases[index].get();
        if (JavaEnv::isSameObject(jEnumeration, javaEnumCase.get())) {
            return enumCase.value;
        }

        index++;
    }

    exceptionTracker.onError(Valdi::Error("Could not resolve enum value"));
    return Valdi::Value();
}

} // namespace ValdiAndroid
