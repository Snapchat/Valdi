//
//  JavaClassDelegate.hpp
//  valdi-android
//
//  Created by Simon Corsin on 2/14/23.
//

#pragma once

#include "valdi/android/JavaClassDelegateUsageStats.hpp"
#include "valdi_core/cpp/Schema/ValueSchemaRegistry.hpp"
#include "valdi_core/cpp/Utils/PlatformValueDelegate.hpp"
#include "valdi_core/jni/JavaClass.hpp"
#include "valdi_core/jni/JavaField.hpp"
#include "valdi_core/jni/JavaMethod.hpp"
#include "valdi_core/jni/JavaValue.hpp"

namespace Valdi {
template<typename ValueType>
class ValueMarshaller;

}

namespace ValdiAndroid {

/**
 Base class for enum, class and interface delegates.

 A delegate may be created unbound, from a descriptor alone, so that resolving a schema does not load
 its JVM class. Its JVM members are then bound on first use, from whichever thread that happens on.
 */
class JavaClassDelegate {
public:
    JavaClassDelegate(Valdi::ValueSchemaRegistrySchemaIdentifier identifier, const Valdi::StringBox& className);
    virtual ~JavaClassDelegate();

    Valdi::ValueSchemaRegistrySchemaIdentifier getIdentifier() const;
    const Valdi::StringBox& getClassName() const;

    Valdi::ValueMarshaller<JavaValue>* getValueMarshaller() const;
    void setValueMarshaller(Valdi::ValueMarshaller<JavaValue>* valueMarshaller);

    Valdi::ClassSchema* getSchema() const;
    void setSchema(Valdi::ClassSchema* schema);

    /**
     Binds the JVM class and members this delegate needs, if not bound yet. Aborts if a member is
     missing, as eager binding does at resolve time.
     */
    virtual void ensureBound() = 0;

#if VALDI_MARSHALLER_USAGE_STATS
    JavaClassDelegateUsageStats& usageStats() {
        return _usageStats;
    }
#endif

private:
    Valdi::ValueSchemaRegistrySchemaIdentifier _identifier;
    Valdi::StringBox _className;
    Valdi::ValueMarshaller<JavaValue>* _valueMarshaller = nullptr;
    Valdi::ClassSchema* _schema = nullptr;
#if VALDI_MARSHALLER_USAGE_STATS
    JavaClassDelegateUsageStats _usageStats;
#endif
};

} // namespace ValdiAndroid
