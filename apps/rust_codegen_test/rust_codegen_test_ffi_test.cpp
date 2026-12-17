#include "valdi_modules/rust_codegen_test/rust_codegen_test_ffi.h"
#include "valdi_core/cpp/JavaScript/ModuleFactoryRegistry.hpp"
#include "valdi_core/cpp/Marshalling/RustValdi.hpp"
#include "valdi_core/cpp/Utils/Marshaller.hpp"
#include "valdi_core/cpp/Utils/Value.hpp"
#include "valdi_core/cpp/Utils/ValueArray.hpp"
#include "valdi_core/cpp/Utils/ValueMap.hpp"
#include "valdi_core/cpp/Utils/ValueTypedArray.hpp"
#include "valdi_core/cpp/Utils/ValueTypedObject.hpp"
#include "valdi_core/cpp/Utils/ValueTypedProxyObject.hpp"

#include <gtest/gtest.h>

#include <cstring>
#include <initializer_list>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

extern "C" bool rust_codegen_test_inline_values_do_not_allocate_handles();
extern "C" bool rust_codegen_test_inline_values_materialize_through_marshaller(size_t expectedTrackedHandles);

using std::string_view;

ValdiRustSlice slice(string_view value) {
    return {reinterpret_cast<const uint8_t*>(value.data()), value.size()};
}

void expectOk(ValdiRustStatus status) {
    if (status.code == 0) {
        return;
    }
    const string_view message =
        status.message.data != nullptr && status.message.len != 0
            ? string_view(reinterpret_cast<const char*>(status.message.data), status.message.len)
            : string_view();
    ADD_FAILURE() << message;
    valdi_rust_buffer_drop(status.message);
}

void expectError(ValdiRustStatus status, string_view expectedMessage) {
    ASSERT_NE(status.code, 0);
    const string_view message =
        status.message.data != nullptr && status.message.len != 0
            ? string_view(reinterpret_cast<const char*>(status.message.data), status.message.len)
            : string_view();
    EXPECT_EQ(message, expectedMessage);
    valdi_rust_buffer_drop(status.message);
}

class ValueHandle {
public:
    explicit ValueHandle(ValdiRustHandle* handle = nullptr) : _handle(handle) {}

    ValueHandle(ValueHandle&& other) noexcept : _handle(std::exchange(other._handle, nullptr)) {}

    ValueHandle& operator=(ValueHandle&& other) noexcept {
        if (this != &other) {
            reset();
            _handle = std::exchange(other._handle, nullptr);
        }
        return *this;
    }

    ValueHandle(const ValueHandle&) = delete;
    ValueHandle& operator=(const ValueHandle&) = delete;

    ~ValueHandle() {
        reset();
    }

    ValdiRustHandle* get() const {
        return _handle;
    }

    const void* borrow() const {
        return valdi_rust_value_borrow(_handle);
    }

private:
    void reset() {
        if (_handle != nullptr) {
            valdi_rust_handle_release(_handle);
            _handle = nullptr;
        }
    }

    ValdiRustHandle* _handle;
};

ValueHandle number(double value) {
    return ValueHandle(Valdi::makeRustHandle(Valdi::Value(value)));
}

ValueHandle boolean(bool value) {
    return ValueHandle(Valdi::makeRustHandle(Valdi::Value(value)));
}

ValueHandle string(string_view value) {
    return ValueHandle(Valdi::makeRustHandle(Valdi::Value(value)));
}

ValueHandle ownedBytes(ValdiRustBuffer buffer) {
    return ValueHandle(Valdi::makeRustHandle(Valdi::Value(
        Valdi::makeShared<Valdi::ValueTypedArray>(Valdi::TypedArrayType::Uint8Array, Valdi::takeRustBytes(buffer)))));
}

ValueHandle array(std::initializer_list<const ValueHandle*> values) {
    std::vector<const void*> references;
    references.reserve(values.size());
    for (const auto* value : values) {
        references.push_back(value->borrow());
    }
    ValdiRustHandle* result = nullptr;
    expectOk(valdi_rust_value_new_array({references.data(), references.size()}, &result));
    return ValueHandle(result);
}

ValueHandle object(std::initializer_list<std::pair<string_view, const ValueHandle*>> entries) {
    std::vector<ValdiRustObjectEntry> values;
    values.reserve(entries.size());
    for (const auto& [key, value] : entries) {
        values.push_back({slice(key), value->borrow()});
    }
    ValdiRustHandle* result = nullptr;
    expectOk(valdi_rust_value_new_object({values.data(), values.size()}, &result));
    return ValueHandle(result);
}

ValdiRustStatus invokeStatus(void* module,
                             size_t method,
                             std::initializer_list<const ValueHandle*> arguments,
                             ValdiRustHandle** out) {
    Valdi::SimpleExceptionTracker exceptionTracker;
    Valdi::Marshaller marshaller(exceptionTracker);
    for (const auto* argument : arguments) {
        marshaller.push(Valdi::getRustHandleValue<Valdi::Value>(argument->get()));
    }
    const auto status = valdi_rust_codegen_test_snap__valdi_modules__rust_codegen_test__calculatormodule_module_invoke(
        module, method, {&marshaller, arguments.size()});
    if (status.code != 0) {
        return status;
    }
    if (static_cast<size_t>(marshaller.size()) != arguments.size() + 1) {
        return Valdi::makeRustErrorStatus("Rust module did not produce exactly one Valdi value");
    }
    *out = Valdi::makeRustHandle(marshaller.get(static_cast<int>(arguments.size())));
    return status;
}

ValueHandle invoke(void* module, size_t method, std::initializer_list<const ValueHandle*> arguments) {
    ValdiRustHandle* result = nullptr;
    expectOk(invokeStatus(module, method, arguments, &result));
    return ValueHandle(result);
}

double asNumber(const ValueHandle& value) {
    double result = 0;
    expectOk(valdi_rust_value_ref_get_number(value.borrow(), &result));
    return result;
}

std::string asString(const ValueHandle& value) {
    ValdiRustString result{};
    expectOk(valdi_rust_value_ref_get_string(value.borrow(), &result));
    std::string string(reinterpret_cast<const char*>(result.slice.data), result.slice.len);
    valdi_rust_buffer_drop(result.owned);
    return string;
}

ValueHandle property(const ValueHandle& value, string_view key) {
    const void* property = nullptr;
    expectOk(valdi_rust_value_ref_get_property(value.borrow(), slice(key), &property));
    ValdiRustHandle* result = nullptr;
    expectOk(valdi_rust_value_clone_ref(property, &result));
    return ValueHandle(result);
}

struct FutureObservation {
    size_t successes = 0;
    size_t errors = 0;
    size_t drops = 0;
    double value = 0;
};

void observeFutureSuccess(void* context, const void* value) {
    auto& observation = *static_cast<FutureObservation*>(context);
    observation.successes++;
    expectOk(valdi_rust_value_ref_get_number(value, &observation.value));
}

void observeFutureError(void* context, ValdiRustSlice) {
    static_cast<FutureObservation*>(context)->errors++;
}

void dropFutureObservation(void* context) {
    static_cast<FutureObservation*>(context)->drops++;
}

TEST(RustCodegenFfiTest, TransfersOwnedRustBytesWithoutCopying) {
    const uint8_t source[] = {1, 2, 3, 4};
    auto buffer = valdi_rust_buffer_clone({source, sizeof(source)});
    const auto* transferredData = buffer.data;
    auto value = ownedBytes(buffer);
    ValdiRustSlice returned{};
    expectOk(valdi_rust_value_ref_get_bytes(value.borrow(), &returned));

    EXPECT_EQ(returned.data, transferredData);
    ASSERT_EQ(returned.len, sizeof(source));
    EXPECT_EQ(std::memcmp(returned.data, source, sizeof(source)), 0);
}

TEST(RustCodegenFfiTest, RetainedByteViewKeepsTheValdiBufferAliveWithoutCopying) {
    const uint8_t source[] = {5, 6, 7, 8};
    ValdiRustBytesView retained{};
    const uint8_t* originalData = nullptr;

    {
        auto buffer = valdi_rust_buffer_clone({source, sizeof(source)});
        originalData = buffer.data;
        auto value = ownedBytes(buffer);
        expectOk(valdi_rust_value_ref_get_bytes_view(value.borrow(), &retained));
        EXPECT_EQ(retained.data, originalData);
        valdi_rust_bytes_view_retain(retained.owner);
    }

    Valdi::SimpleExceptionTracker exceptionTracker;
    Valdi::Marshaller marshaller(exceptionTracker);
    valdi_rust_marshaller_push_bytes_view(&marshaller, retained.owner);
    valdi_rust_bytes_view_release(retained.owner);

    ValdiRustSlice returned{};
    expectOk(valdi_rust_value_ref_get_bytes(marshaller.getValues(), &returned));
    EXPECT_EQ(returned.data, originalData);
    ASSERT_EQ(returned.len, sizeof(source));
    EXPECT_EQ(std::memcmp(returned.data, source, sizeof(source)), 0);
}

TEST(RustCodegenFfiTest, RustEchoRetainsAndReturnsTheOriginalValdiBuffer) {
    const auto baseline = valdi_rust_handle_live_count();
    auto* module = valdi_rust_codegen_test_snap__valdi_modules__rust_codegen_test__calculatormodule_module_create();
    ASSERT_NE(module, nullptr);

    {
        const uint8_t source[] = {9, 10, 11, 12};
        auto buffer = valdi_rust_buffer_clone({source, sizeof(source)});
        const auto* originalData = buffer.data;
        auto input = ownedBytes(buffer);
        auto output = invoke(
            module,
            valdi_rust_codegen_test_snap__valdi_modules__rust_codegen_test__calculatormodule_module_method_echo_bytes,
            {&input});
        input = ValueHandle();

        ValdiRustSlice returned{};
        expectOk(valdi_rust_value_ref_get_bytes(output.borrow(), &returned));
        EXPECT_EQ(returned.data, originalData);
        ASSERT_EQ(returned.len, sizeof(source));
        EXPECT_EQ(std::memcmp(returned.data, source, sizeof(source)), 0);
    }

    valdi_rust_codegen_test_snap__valdi_modules__rust_codegen_test__calculatormodule_module_drop(module);
    EXPECT_EQ(valdi_rust_handle_live_count(), baseline);
}

TEST(RustCodegenFfiTest, ReturnsStatusesForValueErrors) {
    auto scalar = number(42);
    ValdiRustString stringResult{};
    expectError(valdi_rust_value_ref_get_string(scalar.borrow(), &stringResult), "Valdi value is not a string");

    auto values = array({&scalar});
    const void* arrayValue = nullptr;
    expectError(valdi_rust_value_ref_array_get(values.borrow(), 1, &arrayValue), "Valdi array index out of bounds");

    void* schema = nullptr;
    expectError(valdi_rust_register_schema(slice(""), static_cast<ValdiRustSchemaKind>(-1), {nullptr, 0}, &schema),
                "Invalid Rust schema kind");
    EXPECT_EQ(schema, nullptr);
}

TEST(RustCodegenFfiTest, PrimitiveAndUndefinedModuleCallsDoNotAllocateBridgeHandles) {
    EXPECT_TRUE(rust_codegen_test_inline_values_do_not_allocate_handles());
#if defined(VALDI_RUST_TRACK_HANDLES)
    constexpr size_t expectedTrackedHandles = 7;
#else
    constexpr size_t expectedTrackedHandles = 0;
#endif
    EXPECT_TRUE(rust_codegen_test_inline_values_materialize_through_marshaller(expectedTrackedHandles));
    const auto baseline = valdi_rust_handle_live_count();
    auto* module = valdi_rust_codegen_test_snap__valdi_modules__rust_codegen_test__calculatormodule_module_create();
    ASSERT_NE(module, nullptr);

    {
        Valdi::SimpleExceptionTracker exceptionTracker;
        Valdi::Marshaller marshaller(exceptionTracker);
        marshaller.pushDouble(20);
        marshaller.pushDouble(22);
        expectOk(valdi_rust_codegen_test_snap__valdi_modules__rust_codegen_test__calculatormodule_module_invoke(
            module,
            valdi_rust_codegen_test_snap__valdi_modules__rust_codegen_test__calculatormodule_module_method_add,
            {&marshaller, 2}));
        EXPECT_DOUBLE_EQ(marshaller.getDouble(2), 42);
        EXPECT_EQ(valdi_rust_handle_live_count(), baseline);
    }

    {
        Valdi::SimpleExceptionTracker exceptionTracker;
        Valdi::Marshaller marshaller(exceptionTracker);
        marshaller.pushUndefined();
        expectOk(valdi_rust_codegen_test_snap__valdi_modules__rust_codegen_test__calculatormodule_module_invoke(
            module,
            valdi_rust_codegen_test_snap__valdi_modules__rust_codegen_test__calculatormodule_module_method_echo_optional_any,
            {&marshaller, 1}));
        EXPECT_TRUE(marshaller.isNullOrUndefined(1));
        EXPECT_EQ(valdi_rust_handle_live_count(), baseline);
    }

    valdi_rust_codegen_test_snap__valdi_modules__rust_codegen_test__calculatormodule_module_drop(module);
    EXPECT_EQ(valdi_rust_handle_live_count(), baseline);
}

TEST(RustCodegenFfiTest, CallsRustThroughMarshallerAbiAndBalancesOwnedHandles) {
    const auto baseline = valdi_rust_handle_live_count();

    for (size_t iteration = 0; iteration < 1000; iteration++) {
        auto* module = valdi_rust_codegen_test_snap__valdi_modules__rust_codegen_test__calculatormodule_module_create();
        ASSERT_NE(module, nullptr);

        {
            auto left = number(20);
            auto right = number(22);
            auto result = invoke(
                module,
                valdi_rust_codegen_test_snap__valdi_modules__rust_codegen_test__calculatormodule_module_method_add,
                {&left, &right});
            EXPECT_DOUBLE_EQ(asNumber(result), 42);

            auto name = string("Rust");
            auto greeting = invoke(
                module,
                valdi_rust_codegen_test_snap__valdi_modules__rust_codegen_test__calculatormodule_module_method_greet,
                {&name});
            EXPECT_EQ(asString(greeting), "Hello, Rust");

            auto label = string("origin");
            auto enabled = boolean(true);
            auto x = number(3);
            auto point = object({{"x", &x}, {"label", &label}, {"enabled", &enabled}});
            auto pointCopy = invoke(
                module,
                valdi_rust_codegen_test_snap__valdi_modules__rust_codegen_test__calculatormodule_module_method_copy_point,
                {&point});
            EXPECT_DOUBLE_EQ(asNumber(property(pointCopy, "x")), 3);
            EXPECT_EQ(asString(property(pointCopy, "label")), "origin");

            auto one = number(1);
            auto two = number(2);
            auto thirtyNine = number(39);
            auto numbers = array({&one, &two, &thirtyNine});
            auto returnedNumbers = invoke(
                module,
                valdi_rust_codegen_test_snap__valdi_modules__rust_codegen_test__calculatormodule_module_method_echo_numbers,
                {&numbers});
            size_t length = 0;
            expectOk(valdi_rust_value_ref_array_len(returnedNumbers.borrow(), &length));
            EXPECT_EQ(length, 3);
            const void* last = nullptr;
            expectOk(valdi_rust_value_ref_array_get(returnedNumbers.borrow(), 2, &last));
            double lastNumber = 0;
            expectOk(valdi_rust_value_ref_get_number(last, &lastNumber));
            EXPECT_DOUBLE_EQ(lastNumber, 39);

            auto callback = invoke(
                module,
                valdi_rust_codegen_test_snap__valdi_modules__rust_codegen_test__calculatormodule_module_method_make_callback,
                {&left});
            auto callbackResult = invoke(
                module,
                valdi_rust_codegen_test_snap__valdi_modules__rust_codegen_test__calculatormodule_module_method_apply_callback,
                {&right, &callback});
            EXPECT_DOUBLE_EQ(asNumber(callbackResult), 42);

            auto future = invoke(
                module,
                valdi_rust_codegen_test_snap__valdi_modules__rust_codegen_test__calculatormodule_module_method_make_resolved_future,
                {&right});
            FutureObservation observation;
            expectOk(valdi_rust_value_observe_promise(
                future.borrow(), &observation, observeFutureSuccess, observeFutureError, dropFutureObservation));
            EXPECT_EQ(observation.successes, 1);
            EXPECT_EQ(observation.errors, 0);
            EXPECT_EQ(observation.drops, 1);
            EXPECT_DOUBLE_EQ(observation.value, 22);

            if (iteration == 0) {
                ValdiRustHandle* ignored = nullptr;
                expectError(
                    invokeStatus(
                        module,
                        valdi_rust_codegen_test_snap__valdi_modules__rust_codegen_test__calculatormodule_module_method_fail,
                        {},
                        &ignored),
                    "expected Rust failure");
                EXPECT_EQ(ignored, nullptr);
                expectError(
                    invokeStatus(
                        module,
                        valdi_rust_codegen_test_snap__valdi_modules__rust_codegen_test__calculatormodule_module_method_panic_call,
                        {},
                        &ignored),
                    "expected Rust panic");
                EXPECT_EQ(ignored, nullptr);
            }
        }

        valdi_rust_codegen_test_snap__valdi_modules__rust_codegen_test__calculatormodule_module_drop(module);
        EXPECT_EQ(valdi_rust_handle_live_count(), baseline) << "iteration " << iteration;
    }
}

enum class PropertyGetterFailureMode {
    None,
    ErrorMessage,
    NullErrorBuffer,
    NullErrorBufferWithNonZeroLen,
    EmptyRustErrorMessage,
    ZeroValuesPushed,
    TwoValuesPushed,
    TailErrorAfterPopulated,
};

struct OptionalCallbackState {
    double multiplier = 3.0;
    int* drops = nullptr;
};

ValdiRustStatus invokeOptionalCallback(void* instance, ValdiRustCall call) {
    auto* state = static_cast<OptionalCallbackState*>(instance);
    double arg = 0.0;
    const auto status = valdi_rust_value_ref_get_number(valdi_rust_marshaller_get(call.marshaller, 0), &arg);
    if (status.code != 0) {
        return status;
    }
    valdi_rust_marshaller_push_number(call.marshaller, arg * state->multiplier);
    return {0, {nullptr, 0, 0}};
}

void dropOptionalCallback(void* instance) {
    auto* state = static_cast<OptionalCallbackState*>(instance);
    if (state->drops != nullptr) {
        ++(*state->drops);
    }
    delete state;
}

struct DoubleCallContext {
    double arg = 0.0;
    double result = 0.0;
};

ValdiRustStatus pushDoubleArgument(void* context, void* marshaller) {
    valdi_rust_marshaller_push_number(marshaller, static_cast<DoubleCallContext*>(context)->arg);
    return {0, {nullptr, 0, 0}};
}

ValdiRustStatus readDoubleResult(void* context, const void* marshaller, size_t index) {
    return valdi_rust_value_ref_get_number(valdi_rust_marshaller_get(marshaller, index),
                                           &static_cast<DoubleCallContext*>(context)->result);
}

void* registeredNonFunctionPointSchema() {
    static void* schema = nullptr;
    if (schema == nullptr) {
        expectOk(valdi_rust_register_schema(
            slice("c 'TestNonFunctionPoint'{'x':d, 'label':s}"),
            ValdiRustSchemaKindClass,
            {nullptr, 0},
            &schema));
    }
    return schema;
}

struct NonFunctionProxyState {
    double seed = 40.0;
    bool hasTag = false;
    bool hasOnChange = false;
    PropertyGetterFailureMode failureMode = PropertyGetterFailureMode::None;
    int* drops = nullptr;
    int* callbackDrops = nullptr;
};

ValdiRustStatus invokeNonFunctionProxy(void* instance, size_t method, ValdiRustCall call) {
    auto* state = static_cast<NonFunctionProxyState*>(instance);
    if (method == 0) {
        double arg = 0.0;
        const auto status = valdi_rust_value_ref_get_number(valdi_rust_marshaller_get(call.marshaller, 0), &arg);
        if (status.code != 0) {
            return status;
        }
        valdi_rust_marshaller_push_number(call.marshaller, state->seed + arg);
        return {0, {nullptr, 0, 0}};
    }
    if (method == 1) {
        switch (state->failureMode) {
            case PropertyGetterFailureMode::ErrorMessage:
                return valdi_rust_status_error(slice("label getter failed"));
            case PropertyGetterFailureMode::NullErrorBuffer:
                return {1, {nullptr, 0, 0}};
            case PropertyGetterFailureMode::NullErrorBufferWithNonZeroLen:
                return {1, {nullptr, 5, 0}};
            case PropertyGetterFailureMode::EmptyRustErrorMessage:
                return valdi_rust_status_error(slice(""));
            case PropertyGetterFailureMode::ZeroValuesPushed:
                return {0, {nullptr, 0, 0}};
            case PropertyGetterFailureMode::TwoValuesPushed:
                valdi_rust_marshaller_push_string(call.marshaller, slice("first"));
                valdi_rust_marshaller_push_string(call.marshaller, slice("second"));
                return {0, {nullptr, 0, 0}};
            case PropertyGetterFailureMode::None:
            case PropertyGetterFailureMode::TailErrorAfterPopulated:
                break;
        }
        valdi_rust_marshaller_push_string(call.marshaller, slice("counter-label"));
        return {0, {nullptr, 0, 0}};
    }
    if (method == 2) {
        valdi_rust_marshaller_push_number(call.marshaller, 42.5);
        return {0, {nullptr, 0, 0}};
    }
    if (method == 3) {
        valdi_rust_marshaller_push_bool(call.marshaller, 1);
        return {0, {nullptr, 0, 0}};
    }
    if (method == 4) {
        const auto arr = valdi_rust_marshaller_push_array(call.marshaller, 3);
        valdi_rust_marshaller_push_number(call.marshaller, 1.0);
        auto status = valdi_rust_marshaller_set_array_item(call.marshaller, arr, 0);
        if (status.code != 0) {
            return status;
        }
        valdi_rust_marshaller_push_number(call.marshaller, 2.0);
        status = valdi_rust_marshaller_set_array_item(call.marshaller, arr, 1);
        if (status.code != 0) {
            return status;
        }
        valdi_rust_marshaller_push_number(call.marshaller, 39.0);
        return valdi_rust_marshaller_set_array_item(call.marshaller, arr, 2);
    }
    if (method == 5) {
        const auto map = valdi_rust_marshaller_push_map(call.marshaller, 2);
        valdi_rust_marshaller_push_number(call.marshaller, 7.0);
        auto status = valdi_rust_marshaller_put_map_property(call.marshaller, map, slice("x"));
        if (status.code != 0) {
            return status;
        }
        valdi_rust_marshaller_push_string(call.marshaller, slice("origin"));
        return valdi_rust_marshaller_put_map_property(call.marshaller, map, slice("label"));
    }
    if (method == 6) {
        if (state->hasTag) {
            valdi_rust_marshaller_push_string(call.marshaller, slice("release-tag"));
        } else {
            valdi_rust_marshaller_push_undefined(call.marshaller);
        }
        return {0, {nullptr, 0, 0}};
    }
    if (method == 7) {
        if (state->hasOnChange) {
            ValdiRustHandle* callbackHandle = nullptr;
            const auto status = valdi_rust_value_new_function(
                new OptionalCallbackState{3.0, state->callbackDrops},
                invokeOptionalCallback,
                dropOptionalCallback,
                &callbackHandle);
            if (status.code != 0) {
                return status;
            }
            valdi_rust_marshaller_push_value(call.marshaller, valdi_rust_value_borrow(callbackHandle));
            valdi_rust_handle_release(callbackHandle);
        } else {
            valdi_rust_marshaller_push_undefined(call.marshaller);
        }
        return {0, {nullptr, 0, 0}};
    }
    if (method == 8) {
        if (state->failureMode == PropertyGetterFailureMode::TailErrorAfterPopulated) {
            return valdi_rust_status_error(slice("tail getter failed"));
        }
        valdi_rust_marshaller_push_string(call.marshaller, slice("tail-ok"));
        return {0, {nullptr, 0, 0}};
    }
    return valdi_rust_status_error(slice("unexpected method index"));
}

void dropNonFunctionProxy(void* instance) {
    auto* state = static_cast<NonFunctionProxyState*>(instance);
    if (state->drops != nullptr) {
        ++(*state->drops);
    }
    delete state;
}

TEST(RustCodegenFfiTest, RustProxyPopulatesNonFunctionPropertiesAndOptionalFunctions) {
    const auto baseline = valdi_rust_handle_live_count();
    const ValdiRustSchemaFunction dependencies[] = {registeredNonFunctionPointSchema};
    void* schema = nullptr;
    expectOk(valdi_rust_register_schema(
        slice("c+ 'TestNonFunctionProxy'{'add':f|m|(d): d, 'label':s, 'count':d, 'enabled':b, 'scores':a<d>, "
              "'origin':r:'TestNonFunctionPoint', 'tag':s?, 'onChange':f?|m|(d): d, 'tail':s}"),
        ValdiRustSchemaKindClass,
        {dependencies, 1},
        &schema));

    // Absent optional properties + primitive, array, and model properties.
    {
        int drops = 0;
        int callbackDrops = 0;
        ValdiRustHandle* proxyHandle = nullptr;
        expectOk(valdi_rust_value_new_proxy(
            schema,
            9,
            new NonFunctionProxyState{40.0, false, false, PropertyGetterFailureMode::None, &drops, &callbackDrops},
            invokeNonFunctionProxy,
            dropNonFunctionProxy,
            &proxyHandle));
        ValueHandle proxy(proxyHandle);

        const void* addProp = nullptr;
        expectOk(valdi_rust_value_ref_get_property(proxy.borrow(), slice("add"), &addProp));
        EXPECT_TRUE(static_cast<const Valdi::Value*>(addProp)->isFunction());
        DoubleCallContext addCall{2.0, 0.0};
        expectOk(valdi_rust_value_call_function(addProp, &addCall, pushDoubleArgument, readDoubleResult));
        EXPECT_DOUBLE_EQ(addCall.result, 42.0);

        const void* labelProp = nullptr;
        expectOk(valdi_rust_value_ref_get_property(proxy.borrow(), slice("label"), &labelProp));
        EXPECT_EQ(valdi_rust_value_ref_kind(labelProp), ValdiRustValueKindString);
        ValdiRustString labelStr{};
        expectOk(valdi_rust_value_ref_get_string(labelProp, &labelStr));
        EXPECT_EQ(string_view(reinterpret_cast<const char*>(labelStr.slice.data), labelStr.slice.len), "counter-label");
        valdi_rust_buffer_drop(labelStr.owned);

        const void* countProp = nullptr;
        expectOk(valdi_rust_value_ref_get_property(proxy.borrow(), slice("count"), &countProp));
        EXPECT_EQ(valdi_rust_value_ref_kind(countProp), ValdiRustValueKindNumber);
        double count = 0.0;
        expectOk(valdi_rust_value_ref_get_number(countProp, &count));
        EXPECT_DOUBLE_EQ(count, 42.5);

        const void* enabledProp = nullptr;
        expectOk(valdi_rust_value_ref_get_property(proxy.borrow(), slice("enabled"), &enabledProp));
        EXPECT_EQ(valdi_rust_value_ref_kind(enabledProp), ValdiRustValueKindBool);
        uint8_t enabled = 0;
        expectOk(valdi_rust_value_ref_get_bool(enabledProp, &enabled));
        EXPECT_EQ(enabled, 1);

        const void* scoresProp = nullptr;
        expectOk(valdi_rust_value_ref_get_property(proxy.borrow(), slice("scores"), &scoresProp));
        size_t scoresLen = 0;
        expectOk(valdi_rust_value_ref_array_len(scoresProp, &scoresLen));
        EXPECT_EQ(scoresLen, 3u);
        const void* lastScore = nullptr;
        expectOk(valdi_rust_value_ref_array_get(scoresProp, 2, &lastScore));
        double lastScoreValue = 0.0;
        expectOk(valdi_rust_value_ref_get_number(lastScore, &lastScoreValue));
        EXPECT_DOUBLE_EQ(lastScoreValue, 39.0);

        const void* originProp = nullptr;
        expectOk(valdi_rust_value_ref_get_property(proxy.borrow(), slice("origin"), &originProp));
        const void* originXProp = nullptr;
        expectOk(valdi_rust_value_ref_get_property(originProp, slice("x"), &originXProp));
        double originX = 0.0;
        expectOk(valdi_rust_value_ref_get_number(originXProp, &originX));
        EXPECT_DOUBLE_EQ(originX, 7.0);
        const void* originLabelProp = nullptr;
        expectOk(valdi_rust_value_ref_get_property(originProp, slice("label"), &originLabelProp));
        ValdiRustString originLabel{};
        expectOk(valdi_rust_value_ref_get_string(originLabelProp, &originLabel));
        EXPECT_EQ(string_view(reinterpret_cast<const char*>(originLabel.slice.data), originLabel.slice.len), "origin");
        valdi_rust_buffer_drop(originLabel.owned);

        const void* tagProp = nullptr;
        expectOk(valdi_rust_value_ref_get_property(proxy.borrow(), slice("tag"), &tagProp));
        EXPECT_EQ(valdi_rust_value_ref_kind(tagProp), ValdiRustValueKindUndefined);

        const void* onChangeProp = nullptr;
        expectOk(valdi_rust_value_ref_get_property(proxy.borrow(), slice("onChange"), &onChangeProp));
        EXPECT_EQ(valdi_rust_value_ref_kind(onChangeProp), ValdiRustValueKindUndefined);

        proxy = ValueHandle();
        EXPECT_EQ(drops, 1);
        EXPECT_EQ(callbackDrops, 0);
    }

    // Present optional string and present optional callback (callable and cleanly dropped).
    {
        int drops = 0;
        int callbackDrops = 0;
        ValdiRustHandle* proxyHandle = nullptr;
        expectOk(valdi_rust_value_new_proxy(
            schema,
            9,
            new NonFunctionProxyState{40.0, true, true, PropertyGetterFailureMode::None, &drops, &callbackDrops},
            invokeNonFunctionProxy,
            dropNonFunctionProxy,
            &proxyHandle));
        ValueHandle proxy(proxyHandle);

        const void* tagProp = nullptr;
        expectOk(valdi_rust_value_ref_get_property(proxy.borrow(), slice("tag"), &tagProp));
        EXPECT_EQ(valdi_rust_value_ref_kind(tagProp), ValdiRustValueKindString);
        ValdiRustString tagStr{};
        expectOk(valdi_rust_value_ref_get_string(tagProp, &tagStr));
        EXPECT_EQ(string_view(reinterpret_cast<const char*>(tagStr.slice.data), tagStr.slice.len), "release-tag");
        valdi_rust_buffer_drop(tagStr.owned);

        const void* onChangeProp = nullptr;
        expectOk(valdi_rust_value_ref_get_property(proxy.borrow(), slice("onChange"), &onChangeProp));
        EXPECT_TRUE(static_cast<const Valdi::Value*>(onChangeProp)->isFunction());
        DoubleCallContext onChangeCall{14.0, 0.0};
        expectOk(valdi_rust_value_call_function(onChangeProp, &onChangeCall, pushDoubleArgument, readDoubleResult));
        EXPECT_DOUBLE_EQ(onChangeCall.result, 42.0);
        EXPECT_EQ(callbackDrops, 0);

        proxy = ValueHandle();
        EXPECT_EQ(drops, 1);
        EXPECT_EQ(callbackDrops, 1);
    }

    // Getter error paths (error string, null error buffer, empty Rust error, bad stack count, and
    // mid-population failure after an optional callback was already stored) all propagate cleanly
    // and drop every Rust instance exactly once without leaks or double-frees.
    const struct {
        PropertyGetterFailureMode mode;
        bool hasOnChange;
        string_view expectedError;
        int expectedCallbackDrops;
    } errorCases[] = {
        {PropertyGetterFailureMode::ErrorMessage, false, "label getter failed", 0},
        {PropertyGetterFailureMode::NullErrorBuffer, false, "", 0},
        {PropertyGetterFailureMode::NullErrorBufferWithNonZeroLen, false, "", 0},
        {PropertyGetterFailureMode::EmptyRustErrorMessage, false, "", 0},
        {PropertyGetterFailureMode::ZeroValuesPushed, false, "Rust property getter did not produce exactly one Valdi value", 0},
        {PropertyGetterFailureMode::TwoValuesPushed, false, "Rust property getter did not produce exactly one Valdi value", 0},
        {PropertyGetterFailureMode::TailErrorAfterPopulated, true, "tail getter failed", 1},
    };
    for (const auto& errorCase : errorCases) {
        int failedDrops = 0;
        int failedCallbackDrops = 0;
        ValdiRustHandle* failedHandle = nullptr;
        expectError(
            valdi_rust_value_new_proxy(
                schema,
                9,
                new NonFunctionProxyState{
                    40.0, true, errorCase.hasOnChange, errorCase.mode, &failedDrops, &failedCallbackDrops},
                invokeNonFunctionProxy,
                dropNonFunctionProxy,
                &failedHandle),
            errorCase.expectedError);
        EXPECT_EQ(failedHandle, nullptr);
        EXPECT_EQ(failedDrops, 1);
        EXPECT_EQ(failedCallbackDrops, errorCase.expectedCallbackDrops);
    }

    EXPECT_EQ(valdi_rust_handle_live_count(), baseline);
}

int gNonFunctionModuleDrops = 0;
int gNonFunctionModuleCallbackDrops = 0;
bool gNonFunctionModuleHasTag = false;
bool gNonFunctionModuleHasOnChange = false;
PropertyGetterFailureMode gNonFunctionModuleFailureMode = PropertyGetterFailureMode::None;

void* createNonFunctionModule() {
    return new NonFunctionProxyState{
        10.0,
        gNonFunctionModuleHasTag,
        gNonFunctionModuleHasOnChange,
        gNonFunctionModuleFailureMode,
        &gNonFunctionModuleDrops,
        &gNonFunctionModuleCallbackDrops};
}

TEST(RustCodegenFfiTest, RustModulePopulatesNonFunctionProperties) {
    const auto baseline = valdi_rust_handle_live_count();
    const ValdiRustSchemaFunction dependencies[] = {registeredNonFunctionPointSchema};
    void* schema = nullptr;
    expectOk(valdi_rust_register_schema(
        slice("c+ 'TestNonFunctionModule'{'add':f|m|(d): d, 'version':s, 'count':d, 'enabled':b, 'scores':a<d>, "
              "'origin':r:'TestNonFunctionPoint', 'tag':s?, 'onChange':f?|m|(d): d, 'tail':s}"),
        ValdiRustSchemaKindClass,
        {dependencies, 1},
        &schema));

    const string_view modulePath = "rust_codegen_test/src/NonFunctionModule";
    expectOk(valdi_rust_register_module(
        slice(modulePath), schema, 9, createNonFunctionModule, dropNonFunctionProxy, invokeNonFunctionProxy));

    auto factories = Valdi::ModuleFactoryRegistry::sharedInstance()->createModuleFactories(Valdi::Value::undefined());
    std::shared_ptr<snap::valdi_core::ModuleFactory> moduleFactory;
    for (const auto& factory : factories) {
        if (factory->getModulePath().toStringView() == modulePath) {
            moduleFactory = factory;
            break;
        }
    }
    ASSERT_NE(moduleFactory, nullptr);

    // Absent optional properties + primitive, array, and model properties.
    gNonFunctionModuleDrops = 0;
    gNonFunctionModuleCallbackDrops = 0;
    gNonFunctionModuleHasTag = false;
    gNonFunctionModuleHasOnChange = false;
    gNonFunctionModuleFailureMode = PropertyGetterFailureMode::None;
    {
        auto moduleValue = moduleFactory->loadModule();
        ASSERT_FALSE(moduleValue.isError()) << moduleValue.getError().toString();
        auto* proxyObj = moduleValue.getProxyObject();
        ASSERT_NE(proxyObj, nullptr);
        const auto& typedObj = proxyObj->getTypedObject();
        EXPECT_TRUE(typedObj->getProperty(0).isFunction());
        EXPECT_TRUE(typedObj->getProperty(1).isString());
        EXPECT_EQ(typedObj->getProperty(1).toStringBox().toStringView(), "counter-label");
        EXPECT_DOUBLE_EQ(typedObj->getProperty(2).toDouble(), 42.5);
        EXPECT_TRUE(typedObj->getProperty(3).toBool());
        ASSERT_NE(typedObj->getProperty(4).getArray(), nullptr);
        EXPECT_EQ(typedObj->getProperty(4).getArray()->size(), 3u);
        ASSERT_NE(typedObj->getProperty(5).getMap(), nullptr);
        EXPECT_EQ(typedObj->getProperty(5).getMap()->size(), 2u);
        EXPECT_TRUE(typedObj->getProperty(6).isUndefined());
        EXPECT_TRUE(typedObj->getProperty(7).isUndefined());
        EXPECT_EQ(typedObj->getProperty(8).toStringBox().toStringView(), "tail-ok");
    }
    EXPECT_EQ(gNonFunctionModuleDrops, 1);
    EXPECT_EQ(gNonFunctionModuleCallbackDrops, 0);

    // Present optional string and present optional callback.
    gNonFunctionModuleDrops = 0;
    gNonFunctionModuleCallbackDrops = 0;
    gNonFunctionModuleHasTag = true;
    gNonFunctionModuleHasOnChange = true;
    gNonFunctionModuleFailureMode = PropertyGetterFailureMode::None;
    {
        auto moduleValue = moduleFactory->loadModule();
        ASSERT_FALSE(moduleValue.isError()) << moduleValue.getError().toString();
        const auto& typedObj = moduleValue.getProxyObject()->getTypedObject();
        EXPECT_EQ(typedObj->getProperty(6).toStringBox().toStringView(), "release-tag");
        ASSERT_TRUE(typedObj->getProperty(7).isFunction());
        DoubleCallContext onChangeCall{14.0, 0.0};
        expectOk(valdi_rust_value_call_function(
            &typedObj->getProperty(7), &onChangeCall, pushDoubleArgument, readDoubleResult));
        EXPECT_DOUBLE_EQ(onChangeCall.result, 42.0);
        EXPECT_EQ(gNonFunctionModuleCallbackDrops, 0);
    }
    EXPECT_EQ(gNonFunctionModuleDrops, 1);
    EXPECT_EQ(gNonFunctionModuleCallbackDrops, 1);

    // Error paths including null error buffer, wrong stack count, and mid-population teardown.
    const struct {
        PropertyGetterFailureMode mode;
        bool hasOnChange;
        string_view expectedError;
        int expectedCallbackDrops;
    } errorCases[] = {
        {PropertyGetterFailureMode::ErrorMessage, false, "label getter failed", 0},
        {PropertyGetterFailureMode::NullErrorBuffer, false, "", 0},
        {PropertyGetterFailureMode::EmptyRustErrorMessage, false, "", 0},
        {PropertyGetterFailureMode::ZeroValuesPushed, false, "Rust property getter did not produce exactly one Valdi value", 0},
        {PropertyGetterFailureMode::TailErrorAfterPopulated, true, "tail getter failed", 1},
    };
    for (const auto& errorCase : errorCases) {
        gNonFunctionModuleDrops = 0;
        gNonFunctionModuleCallbackDrops = 0;
        gNonFunctionModuleHasTag = true;
        gNonFunctionModuleHasOnChange = errorCase.hasOnChange;
        gNonFunctionModuleFailureMode = errorCase.mode;
        auto failedModule = moduleFactory->loadModule();
        EXPECT_TRUE(failedModule.isError());
        EXPECT_EQ(failedModule.getError().getMessage().toStringView(), errorCase.expectedError);
        EXPECT_EQ(gNonFunctionModuleDrops, 1);
        EXPECT_EQ(gNonFunctionModuleCallbackDrops, errorCase.expectedCallbackDrops);
    }

    EXPECT_EQ(valdi_rust_handle_live_count(), baseline);
}

} // namespace
