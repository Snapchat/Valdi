//
//  JavaEnumClassDelegate.hpp
//  valdi-android
//
//  Created by Simon Corsin on 2/15/23.
//

#pragma once

#include "valdi/android/AndroidValueMarshallerRegistry.hpp"
#include "valdi/android/JavaClassDelegate.hpp"
#include "valdi/android/LazyJavaBinding.hpp"
#include "valdi_core/jni/IndirectJavaGlobalRef.hpp"
#include <memory>
#include <vector>

namespace ValdiAndroid {

struct JavaEnumClassBinding {
    JavaClass cls;
    std::vector<IndirectJavaGlobalRef> cases;
};

/**
 Concrete implementation of JavaClassDelegate which integrates the PlatformEnumClassDelegate API.
 Allows the ValueMarshallerRegistry to create and resolve enum values from a Java enum class.
 */
class JavaEnumClassDelegate : public Valdi::PlatformEnumClassDelegate<JavaValue>, public JavaClassDelegate {
public:
    /**
     Creates a delegate whose enum class is bound, and initialized, on first use. Pass [binding] to
     create it bound.
     */
    JavaEnumClassDelegate(Valdi::ValueSchemaRegistrySchemaIdentifier identifier,
                          const Valdi::StringBox& className,
                          const Valdi::Ref<Valdi::EnumSchema>& enumSchema,
                          FieldNameMap fieldMap,
                          std::unique_ptr<JavaEnumClassBinding> binding);
    ~JavaEnumClassDelegate() override;

    JavaValue newEnum(size_t enumCaseIndex, bool asBoxed, Valdi::ExceptionTracker& exceptionTracker) final;

    Valdi::Value enumCaseToValue(const JavaValue& enumeration,
                                 bool isBoxed,
                                 Valdi::ExceptionTracker& exceptionTracker) final;

    void ensureBound() final;

    static std::unique_ptr<JavaEnumClassBinding> bind(JavaClass cls,
                                                      const Valdi::StringBox& className,
                                                      const Valdi::EnumSchema& enumSchema,
                                                      const FieldNameMap& fieldMap);

private:
    Valdi::Ref<Valdi::EnumSchema> _enumSchema;
    FieldNameMap _fieldMap;
    LazyJavaBinding<JavaEnumClassBinding> _binding;

    const JavaEnumClassBinding& getBinding();
};

} // namespace ValdiAndroid
