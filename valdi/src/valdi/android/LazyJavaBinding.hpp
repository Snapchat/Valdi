//
//  LazyJavaBinding.hpp
//  valdi-android
//

#pragma once

#include <atomic>
#include <memory>
#include <utility>

namespace ValdiAndroid {

/**
 Holds a value that is built on first use and then published to every thread.

 Building runs without any lock held: a JVM binding can run static initializers that re-enter Valdi
 and marshall the same type, which would deadlock on a lock held across the build. Concurrent first
 uses may each build a value; the first one published wins and the others are destroyed, so builds
 must be idempotent (JNI field and method IDs are stable) and their destructors must free whatever
 they acquired (global refs). Once published, a read is a single acquire load.
 */
template<typename T>
class LazyJavaBinding {
public:
    LazyJavaBinding() = default;
    explicit LazyJavaBinding(std::unique_ptr<T> value) : _value(value.release()) {}

    ~LazyJavaBinding() {
        delete _value.load(std::memory_order_acquire);
    }

    LazyJavaBinding(const LazyJavaBinding&) = delete;
    LazyJavaBinding& operator=(const LazyJavaBinding&) = delete;

    const T* getIfBound() const {
        return _value.load(std::memory_order_acquire);
    }

    /**
     Returns the published value, building it with [build] if none is published yet. [build] returns a
     std::unique_ptr<T>; a null result is a failed build, which publishes nothing and returns null so
     a later call can retry.
     */
    template<typename Build>
    const T* getOrBind(Build&& build) {
        auto* value = _value.load(std::memory_order_acquire);
        if (value != nullptr) {
            return value;
        }
        return bindSlow(std::forward<Build>(build));
    }

private:
    std::atomic<T*> _value{nullptr};

    template<typename Build>
    const T* bindSlow(Build&& build) {
        std::unique_ptr<T> built = build();
        if (built == nullptr) {
            return nullptr;
        }
        T* expected = nullptr;
        if (_value.compare_exchange_strong(
                expected, built.get(), std::memory_order_acq_rel, std::memory_order_acquire)) {
            return built.release();
        }
        // Another thread published first; ours is dropped here.
        return expected;
    }
};

} // namespace ValdiAndroid
