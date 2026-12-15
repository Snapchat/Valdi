//
//  JavaObjectClassDelegate.hpp
//  valdi-android
//
//  Created by Simon Corsin on 2/17/23.
//

#pragma once

#include "valdi/android/AndroidValueMarshallerRegistry.hpp"
#include "valdi/android/JavaClassDelegate.hpp"
#include "valdi/android/LazyJavaBinding.hpp"
#include <memory>
#include <vector>

namespace ValdiAndroid {

struct JavaObjectClassBinding {
    JavaClass cls;
    JavaMethodBase constructor;
    std::vector<AnyJavaField> fields;
};

/**
 Concrete implementation of JavaClassDelegate which integrates the PlatformObjectClassDelegate API.
 Allows the ValueMarshallerRegistry to create and retrieve properties from Java objects.
 */
class JavaObjectClassDelegate : public Valdi::PlatformObjectClassDelegate<JavaValue>, public JavaClassDelegate {
public:
    /**
     Creates a delegate whose JVM class is bound on first use. Pass [binding] to create it bound.
     */
    JavaObjectClassDelegate(Valdi::ValueSchemaRegistrySchemaIdentifier identifier,
                            const Valdi::StringBox& className,
                            const Valdi::Ref<Valdi::ClassSchema>& schema,
                            FieldNameMap fieldMap,
                            std::unique_ptr<JavaObjectClassBinding> binding);
    ~JavaObjectClassDelegate() override;

    JavaValue newObject(const JavaValue* propertyValues, Valdi::ExceptionTracker& exceptionTracker) final;

    JavaValue getProperty(const JavaValue& object,
                          size_t propertyIndex,
                          Valdi::ExceptionTracker& exceptionTracker) final;

    Valdi::Ref<Valdi::ValueTypedProxyObject> newProxy(const JavaValue& object,
                                                      const Valdi::Ref<Valdi::ValueTypedObject>& typedObject,
                                                      Valdi::ExceptionTracker& exceptionTracker) final;

    void ensureBound() final;

    static std::unique_ptr<JavaObjectClassBinding> bind(JavaClass cls,
                                                        const Valdi::ClassSchema& schema,
                                                        const FieldNameMap& fieldMap);

private:
    Valdi::Ref<Valdi::ClassSchema> _classSchema;
    FieldNameMap _fieldMap;
    LazyJavaBinding<JavaObjectClassBinding> _binding;

    const JavaObjectClassBinding& getBinding();
};

} // namespace ValdiAndroid
