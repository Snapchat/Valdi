#pragma once

#include "utils/base/NonCopyable.hpp"
#include "valdi/runtime/JavaScript/JavaScriptTypes.hpp"
#include "valdi_core/cpp/Utils/FlatMap.hpp"
#include "valdi_core/cpp/Utils/StringBox.hpp"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace Valdi {

class IJavaScriptContext;
class ValueMap;

class JavaScriptLiteralFactoryCache : public snap::NonCopyable {
public:
    static constexpr size_t kMaxMapKeys = 64;
    static constexpr size_t kMaxObjectProperties = 1024;

    struct Options {
        size_t untypedMapMinKeys = 3;
        size_t typedMapFieldMinKeys = 1;
        size_t typedObjectMinKeys = 5;
        size_t maxKeys = kMaxMapKeys;
        size_t maxObjectProperties = 256;
        size_t maxObjectFactories = 256;
        size_t promoteAfter = 4;
        size_t capacity = 64;
        size_t candidateCapacity = 256;
        size_t windowSize = 512;
        size_t bypassMissPercent = 50;
        size_t bypassWindows = 8;
        bool failCompileForTesting = false;
        bool collideSignaturesForTesting = false;
        std::function<std::string(const std::string&)> transformSourceForTesting;
    };

    enum class Path : uint8_t { UntypedMap, TypedMapField, TypedObject };

    struct Stats {
        size_t lookups = 0;
        size_t hits = 0;
        size_t compiles = 0;
        size_t objectFactoryCompiles = 0;
        size_t evictions = 0;
        size_t bypassedWindows = 0;
        size_t size = 0;
        bool disabled = false;
        bool bypassing = false;
    };

    JavaScriptLiteralFactoryCache(IJavaScriptContext& jsContext, const Options& options);
    ~JavaScriptLiteralFactoryCache();

    const Options& getOptions() const;

    bool acceptsKeyCount(size_t keyCount, Path path) const;

    bool lookup(const ValueMap& map, uint64_t& outSignature, Path path);

    const JSValueRef* getFactory(uint64_t signature, const ValueMap& map) const;

    JSValueRef newObjectFromFactory(uint64_t signature,
                                    const ValueMap& map,
                                    JSValueRef* values,
                                    JSExceptionTracker& exceptionTracker);

    JSValueRef compileObjectFactory(const std::vector<StringBox>& keys);

    void clear();

    Stats getStats() const;

    static std::optional<std::string> makeFactorySource(const std::vector<StringBox>& keys);

private:
    struct Slot {
        const void* key = nullptr;
        size_t index = 0;
    };

    struct Entry {
        std::vector<StringBox> keys;
        std::vector<Slot> slots;
        JSValueRef factory;
        uint64_t lastUse = 0;
        bool keySet = false;
    };

    struct Candidate {
        std::vector<StringBox> keys;
        size_t seenCount = 0;
        bool unsupported = false;
        bool keySet = false;
    };

    IJavaScriptContext& _jsContext;
    Options _options;
    FlatMap<uint64_t, Entry> _entries;
    FlatMap<uint64_t, Candidate> _candidates;
    uint64_t _tick = 0;
    size_t _windowLookups = 0;
    size_t _windowMisses = 0;
    size_t _bypassRemaining = 0;
    Stats _stats;
    bool _disabled = false;

    void onMiss();
    bool promote(uint64_t signature, Candidate& candidate);
    JSValueRef compile(const std::string& source);
    void evictLeastRecentlyUsed();
};

} // namespace Valdi
