#include "valdi/runtime/JavaScript/JavaScriptLiteralFactoryCache.hpp"

#include "valdi/runtime/Interfaces/IJavaScriptContext.hpp"
#include "valdi/runtime/JavaScript/JavaScriptFunctionCallContext.hpp"
#include "valdi_core/cpp/Utils/ValueMap.hpp"

#include <algorithm>
#include <array>
#include <fmt/format.h>

namespace Valdi {

namespace {

uint64_t computeSignature(const ValueMap& map) {
    uint64_t hash = 0x9E3779B97F4A7C15ULL ^ static_cast<uint64_t>(map.size());
    for (const auto& it : map) {
        hash ^= static_cast<uint64_t>(reinterpret_cast<uintptr_t>(it.first.getInternedString().get()));
        hash *= 0xFF51AFD7ED558CCDULL;
        hash ^= hash >> 33;
    }
    return hash;
}

bool keysMatch(const std::vector<StringBox>& keys, const ValueMap& map) {
    if (keys.size() != map.size()) {
        return false;
    }
    size_t i = 0;
    for (const auto& it : map) {
        if (keys[i++] != it.first) {
            return false;
        }
    }
    return true;
}

std::vector<StringBox> copyKeys(const ValueMap& map) {
    std::vector<StringBox> keys;
    keys.reserve(map.size());
    for (const auto& it : map) {
        keys.emplace_back(it.first);
    }
    return keys;
}

constexpr size_t kEmptySlot = static_cast<size_t>(-1);

uint64_t hashKey(const StringBox& key) {
    auto hash = static_cast<uint64_t>(reinterpret_cast<uintptr_t>(key.getInternedString().get()));
    hash ^= hash >> 33;
    hash *= 0xFF51AFD7ED558CCDULL;
    hash ^= hash >> 33;
    hash *= 0xC4CEB9FE1A85EC53ULL;
    hash ^= hash >> 33;
    return hash;
}

uint64_t computeKeySetSignature(const ValueMap& map) {
    uint64_t sum = 0;
    uint64_t rotatedXor = 0;
    for (const auto& it : map) {
        auto hash = hashKey(it.first);
        sum += hash;
        rotatedXor ^= (hash << 29) | (hash >> 35);
    }
    uint64_t hash = 0xC2B2AE3D27D4EB4FULL ^ static_cast<uint64_t>(map.size());
    hash ^= sum;
    hash *= 0xFF51AFD7ED558CCDULL;
    hash ^= hash >> 33;
    hash ^= rotatedXor;
    hash *= 0xC4CEB9FE1A85EC53ULL;
    hash ^= hash >> 33;
    return hash;
}

std::vector<StringBox> copyKeysSortedByIdentity(const ValueMap& map) {
    auto keys = copyKeys(map);
    std::sort(keys.begin(), keys.end());
    return keys;
}

bool keySetMatchesSortedKeys(const std::vector<StringBox>& sortedKeys, const ValueMap& map) {
    if (sortedKeys.size() != map.size()) {
        return false;
    }
    for (const auto& it : map) {
        if (!std::binary_search(sortedKeys.begin(), sortedKeys.end(), it.first)) {
            return false;
        }
    }
    return true;
}

std::optional<std::vector<StringBox>> canonicalKeyOrder(const std::vector<StringBox>& keys) {
    auto sorted = keys;
    std::sort(sorted.begin(), sorted.end(), [](const StringBox& left, const StringBox& right) {
        return left.toStringView() < right.toStringView();
    });
    for (size_t i = 1; i < sorted.size(); i++) {
        if (sorted[i - 1].toStringView() == sorted[i].toStringView()) {
            // Two keys with the same characters become one property, and which value wins depends on the order.
            return std::nullopt;
        }
    }
    return sorted;
}

void appendUnicodeEscape(std::string& out, uint32_t codeUnit) {
    fmt::format_to(std::back_inserter(out), "\\u{:04x}", codeUnit);
}

bool appendQuotedKey(std::string& out, std::string_view key) {
    if (key == "__proto__") {
        return false;
    }

    out += '"';
    const auto* bytes = reinterpret_cast<const uint8_t*>(key.data());
    size_t size = key.size();
    size_t i = 0;
    while (i < size) {
        uint8_t c = bytes[i];
        if (c < 0x80) {
            if (c == 0) {
                // QuickJS sets map keys through a C string, which would stop at the NUL.
                return false;
            }
            if (c == '"' || c == '\\') {
                out += '\\';
                out += static_cast<char>(c);
            } else if (c < 0x20 || c == 0x7F) {
                appendUnicodeEscape(out, c);
            } else {
                out += static_cast<char>(c);
            }
            i++;
            continue;
        }

        uint32_t codePoint;
        size_t length;
        if ((c & 0xE0) == 0xC0) {
            codePoint = c & 0x1F;
            length = 2;
        } else if ((c & 0xF0) == 0xE0) {
            codePoint = c & 0x0F;
            length = 3;
        } else if ((c & 0xF8) == 0xF0) {
            codePoint = c & 0x07;
            length = 4;
        } else {
            return false;
        }
        if (i + length > size) {
            return false;
        }
        for (size_t j = 1; j < length; j++) {
            uint8_t continuation = bytes[i + j];
            if ((continuation & 0xC0) != 0x80) {
                return false;
            }
            codePoint = (codePoint << 6) | (continuation & 0x3F);
        }
        static constexpr uint32_t kMinCodePointForLength[] = {0, 0, 0x80, 0x800, 0x10000};
        if (codePoint < kMinCodePointForLength[length] || codePoint > 0x10FFFF ||
            (codePoint >= 0xD800 && codePoint <= 0xDFFF)) {
            return false;
        }
        if (codePoint >= 0x10000) {
            codePoint -= 0x10000;
            appendUnicodeEscape(out, 0xD800 + (codePoint >> 10));
            appendUnicodeEscape(out, 0xDC00 + (codePoint & 0x3FF));
        } else {
            appendUnicodeEscape(out, codePoint);
        }
        i += length;
    }
    out += '"';
    return true;
}

template<typename SlotType>
std::vector<SlotType> makeSlots(const std::vector<StringBox>& keys) {
    size_t capacity = 2;
    while (capacity < keys.size() * 2) {
        capacity <<= 1;
    }
    std::vector<SlotType> slots(capacity);
    for (auto& slot : slots) {
        slot.index = kEmptySlot;
    }
    for (size_t i = 0; i < keys.size(); i++) {
        auto position = static_cast<size_t>(hashKey(keys[i])) & (capacity - 1);
        while (slots[position].index != kEmptySlot) {
            position = (position + 1) & (capacity - 1);
        }
        slots[position].key = keys[i].getInternedString().get();
        slots[position].index = i;
    }
    return slots;
}

template<typename SlotType>
size_t findSlot(const std::vector<SlotType>& slots, const StringBox& key) {
    const void* identity = key.getInternedString().get();
    auto mask = slots.size() - 1;
    auto position = static_cast<size_t>(hashKey(key)) & mask;
    while (true) {
        const auto& slot = slots[position];
        if (slot.index == kEmptySlot || slot.key == identity) {
            return slot.index;
        }
        position = (position + 1) & mask;
    }
}

template<typename EntryType>
bool entryMatches(const EntryType& entry, const ValueMap& map) {
    if (!entry.keySet) {
        return keysMatch(entry.keys, map);
    }
    if (entry.keys.size() != map.size()) {
        return false;
    }
    for (const auto& it : map) {
        if (findSlot(entry.slots, it.first) == kEmptySlot) {
            return false;
        }
    }
    return true;
}

template<typename EntryType>
bool placeValuesInKeySetOrder(const EntryType& entry, const ValueMap& map, JSValueRef* values) {
    auto size = map.size();
    if (entry.keys.size() != size || size > JavaScriptLiteralFactoryCache::kMaxMapKeys) {
        return false;
    }
    std::array<uint8_t, JavaScriptLiteralFactoryCache::kMaxMapKeys> slotOfValue;
    size_t i = 0;
    for (const auto& it : map) {
        auto slot = findSlot(entry.slots, it.first);
        if (slot == kEmptySlot) {
            return false;
        }
        slotOfValue[i++] = static_cast<uint8_t>(slot);
    }
    for (i = 0; i < size; i++) {
        while (slotOfValue[i] != i) {
            auto target = slotOfValue[i];
            std::swap(values[i], values[target]);
            std::swap(slotOfValue[i], slotOfValue[target]);
        }
    }
    return true;
}

} // namespace

JavaScriptLiteralFactoryCache::JavaScriptLiteralFactoryCache(IJavaScriptContext& jsContext,
                                                                   const Options& options)
    : _jsContext(jsContext), _options(options) {
    _options.maxKeys = std::min(_options.maxKeys, kMaxMapKeys);
    _options.maxObjectProperties = std::min(_options.maxObjectProperties, kMaxObjectProperties);
}

JavaScriptLiteralFactoryCache::~JavaScriptLiteralFactoryCache() = default;

const JavaScriptLiteralFactoryCache::Options& JavaScriptLiteralFactoryCache::getOptions() const {
    return _options;
}

bool JavaScriptLiteralFactoryCache::acceptsKeyCount(size_t keyCount, Path path) const {
    if (path == Path::TypedObject) {
        return !_disabled && keyCount >= _options.typedObjectMinKeys && keyCount <= _options.maxObjectProperties;
    }
    auto minKeys = path == Path::TypedMapField ? _options.typedMapFieldMinKeys : _options.untypedMapMinKeys;
    return !_disabled && keyCount >= minKeys && keyCount <= _options.maxKeys;
}

bool JavaScriptLiteralFactoryCache::lookup(const ValueMap& map, uint64_t& outSignature, Path path) {
    if (!acceptsKeyCount(map.size(), path)) {
        return false;
    }

    _stats.lookups++;
    _windowLookups++;

    auto keySet = path == Path::TypedMapField;
    uint64_t signature = 0;
    if (!_options.collideSignaturesForTesting) {
        signature = keySet ? computeKeySetSignature(map) : computeSignature(map);
    }
    outSignature = signature;
    auto entryIt = _entries.find(signature);
    if (entryIt != _entries.end() && entryIt->second.keySet == keySet && entryMatches(entryIt->second, map)) {
        _stats.hits++;
        entryIt->second.lastUse = ++_tick;
        return true;
    }

    onMiss();
    if (_bypassRemaining > 0) {
        return false;
    }

    auto candidateIt = _candidates.find(signature);
    if (candidateIt == _candidates.end()) {
        if (_candidates.size() >= _options.candidateCapacity) {
            _candidates.clear();
        }
        _candidates[signature] = Candidate{keySet ? copyKeysSortedByIdentity(map) : copyKeys(map), 1, false, keySet};
        return false;
    }

    auto& candidate = candidateIt->second;
    if (candidate.keySet != keySet ||
        !(keySet ? keySetMatchesSortedKeys(candidate.keys, map) : keysMatch(candidate.keys, map))) {
        candidate = Candidate{keySet ? copyKeysSortedByIdentity(map) : copyKeys(map), 1, false, keySet};
        return false;
    }

    if (candidate.unsupported || ++candidate.seenCount < _options.promoteAfter) {
        return false;
    }

    return promote(signature, candidate);
}

const JSValueRef* JavaScriptLiteralFactoryCache::getFactory(uint64_t signature, const ValueMap& map) const {
    auto entryIt = _entries.find(signature);
    if (entryIt == _entries.end() || !entryMatches(entryIt->second, map)) {
        return nullptr;
    }
    return &entryIt->second.factory;
}

JSValueRef JavaScriptLiteralFactoryCache::newObjectFromFactory(uint64_t signature,
                                                               const ValueMap& map,
                                                               JSValueRef* values,
                                                               JSExceptionTracker& exceptionTracker) {
    const std::vector<StringBox>* valueKeys = nullptr;
    auto entryIt = _entries.find(signature);
    if (entryIt != _entries.end()) {
        const auto& entry = entryIt->second;
        auto ready = entry.keySet ? placeValuesInKeySetOrder(entry, map, values) : keysMatch(entry.keys, map);
        if (ready) {
            if (entry.keySet) {
                valueKeys = &entry.keys;
            }
            JSFunctionCallContext callContext(_jsContext, values, map.size(), exceptionTracker);
            auto object = _jsContext.callObjectAsFunction(entry.factory.get(), callContext);
            if (exceptionTracker) {
                return object;
            }
            // A factory call can hit a JS stack depth or termination condition the C API path does not;
            // retrying on the generic path keeps flag-on output identical to flag-off.
            exceptionTracker.clearError();
        }
    }

    auto object = _jsContext.newObject(exceptionTracker);
    if (!exceptionTracker) {
        return _jsContext.newUndefined();
    }

    if (valueKeys != nullptr) {
        for (size_t i = 0; i < valueKeys->size(); i++) {
            _jsContext.setObjectProperty(
                object.get(), (*valueKeys)[i].toStringView(), values[i].get(), exceptionTracker);
            if (!exceptionTracker) {
                return _jsContext.newUndefined();
            }
        }
        return object;
    }

    size_t i = 0;
    for (const auto& it : map) {
        _jsContext.setObjectProperty(object.get(), it.first.toStringView(), values[i++].get(), exceptionTracker);
        if (!exceptionTracker) {
            return _jsContext.newUndefined();
        }
    }

    return object;
}

void JavaScriptLiteralFactoryCache::onMiss() {
    _windowMisses++;
    if (_windowLookups < _options.windowSize) {
        return;
    }

    if (_bypassRemaining > 0) {
        _bypassRemaining--;
    } else if (_windowMisses * 100 > _windowLookups * _options.bypassMissPercent) {
        _bypassRemaining = _options.bypassWindows;
        _stats.bypassedWindows++;
        _candidates.clear();
    }
    _windowLookups = 0;
    _windowMisses = 0;
}

bool JavaScriptLiteralFactoryCache::promote(uint64_t signature, Candidate& candidate) {
    auto keySet = candidate.keySet;
    std::optional<std::vector<StringBox>> canonicalKeys;
    if (keySet) {
        // Typed map fields arrive with one key set in many iteration orders, so each set gets one factory
        // and the JS object lists its keys in sorted order.
        canonicalKeys = canonicalKeyOrder(candidate.keys);
        if (!canonicalKeys) {
            candidate.unsupported = true;
            return false;
        }
    }
    auto source = makeFactorySource(keySet ? canonicalKeys.value() : candidate.keys);
    if (!source) {
        candidate.unsupported = true;
        return false;
    }

    auto keys = keySet ? std::move(canonicalKeys.value()) : std::move(candidate.keys);
    _candidates.erase(signature);

    auto factory = compile(source.value());
    if (factory.empty()) {
        return false;
    }

    if (_entries.size() >= _options.capacity) {
        evictLeastRecentlyUsed();
    }

    auto& entry = _entries[signature];
    entry.keys = std::move(keys);
    entry.slots = keySet ? makeSlots<Slot>(entry.keys) : std::vector<Slot>();
    entry.keySet = keySet;
    entry.factory = std::move(factory);
    entry.lastUse = ++_tick;
    _stats.compiles++;
    return true;
}

JSValueRef JavaScriptLiteralFactoryCache::compileObjectFactory(const std::vector<StringBox>& keys) {
    if (_disabled || _stats.objectFactoryCompiles >= _options.maxObjectFactories) {
        return JSValueRef();
    }
    auto source = makeFactorySource(keys);
    if (!source) {
        return JSValueRef();
    }
    auto factory = compile(source.value());
    if (!factory.empty()) {
        _stats.objectFactoryCompiles++;
    }
    return factory;
}

JSValueRef JavaScriptLiteralFactoryCache::compile(const std::string& source) {
    JSExceptionTracker exceptionTracker(_jsContext);
    JSValueRef factory;
    if (_options.failCompileForTesting) {
        exceptionTracker.onError("Simulated literal factory compile failure");
    } else if (_options.transformSourceForTesting) {
        factory = _jsContext.evaluate(
            _options.transformSourceForTesting(source), "valdi_literal_factory.js", exceptionTracker);
    } else {
        factory = _jsContext.evaluate(source, "valdi_literal_factory.js", exceptionTracker);
    }
    if (!exceptionTracker || !_jsContext.isValueFunction(factory.get())) {
        // Engines without a runtime compiler (lean Hermes) fail here; they keep the generic path from now on.
        exceptionTracker.clearError();
        clear();
        _disabled = true;
        return JSValueRef();
    }
    return _jsContext.ensureRetainedValue(std::move(factory));
}

void JavaScriptLiteralFactoryCache::evictLeastRecentlyUsed() {
    auto oldest = _entries.begin();
    for (auto it = _entries.begin(); it != _entries.end(); ++it) {
        if (it->second.lastUse < oldest->second.lastUse) {
            oldest = it;
        }
    }
    if (oldest != _entries.end()) {
        _entries.erase(oldest);
        _stats.evictions++;
    }
}

void JavaScriptLiteralFactoryCache::clear() {
    _entries.clear();
    _candidates.clear();
}

JavaScriptLiteralFactoryCache::Stats JavaScriptLiteralFactoryCache::getStats() const {
    auto stats = _stats;
    stats.size = _entries.size();
    stats.disabled = _disabled;
    stats.bypassing = _bypassRemaining > 0;
    return stats;
}

std::optional<std::string> JavaScriptLiteralFactoryCache::makeFactorySource(const std::vector<StringBox>& keys) {
    std::string source = "(function(";
    for (size_t i = 0; i < keys.size(); i++) {
        if (i > 0) {
            source += ',';
        }
        fmt::format_to(std::back_inserter(source), "a{}", i);
    }
    source += "){return {";
    for (size_t i = 0; i < keys.size(); i++) {
        if (i > 0) {
            source += ',';
        }
        if (!appendQuotedKey(source, keys[i].toStringView())) {
            return std::nullopt;
        }
        fmt::format_to(std::back_inserter(source), ":a{}", i);
    }
    source += "};})";
    return source;
}

} // namespace Valdi
