//
//  LazyJavaBinding_tests.cpp
//  valdi
//

#include "valdi/android/LazyJavaBinding.hpp"
#include <gtest/gtest.h>

#include <atomic>
#include <thread>
#include <vector>

using namespace ValdiAndroid;

namespace ValdiTest {

namespace {

struct CountedBinding {
    explicit CountedBinding(int value, std::atomic<int>& destroyed) : value(value), destroyed(destroyed) {}
    ~CountedBinding() {
        destroyed++;
    }

    int value;
    std::atomic<int>& destroyed;
};

} // namespace

TEST(LazyJavaBinding, isUnboundUntilFirstUse) {
    std::atomic<int> destroyed{0};
    LazyJavaBinding<CountedBinding> binding;
    ASSERT_EQ(nullptr, binding.getIfBound());

    int builds = 0;
    const auto* value = binding.getOrBind([&]() {
        builds++;
        return std::make_unique<CountedBinding>(42, destroyed);
    });

    ASSERT_NE(nullptr, value);
    ASSERT_EQ(42, value->value);
    ASSERT_EQ(value, binding.getIfBound());
    ASSERT_EQ(1, builds);
}

TEST(LazyJavaBinding, buildsOnlyOnceWhenAlreadyBound) {
    std::atomic<int> destroyed{0};
    LazyJavaBinding<CountedBinding> binding;
    int builds = 0;
    auto build = [&]() {
        builds++;
        return std::make_unique<CountedBinding>(builds, destroyed);
    };

    const auto* first = binding.getOrBind(build);
    const auto* second = binding.getOrBind(build);

    ASSERT_EQ(first, second);
    ASSERT_EQ(1, builds);
    ASSERT_EQ(0, destroyed);
}

TEST(LazyJavaBinding, canBeCreatedBound) {
    std::atomic<int> destroyed{0};
    LazyJavaBinding<CountedBinding> binding(std::make_unique<CountedBinding>(7, destroyed));

    int builds = 0;
    const auto* value = binding.getOrBind([&]() {
        builds++;
        return std::make_unique<CountedBinding>(8, destroyed);
    });

    ASSERT_EQ(7, value->value);
    ASSERT_EQ(0, builds);
}

TEST(LazyJavaBinding, failedBuildPublishesNothingAndCanBeRetried) {
    std::atomic<int> destroyed{0};
    LazyJavaBinding<CountedBinding> binding;

    const auto* failed = binding.getOrBind([&]() { return std::unique_ptr<CountedBinding>(); });
    ASSERT_EQ(nullptr, failed);
    ASSERT_EQ(nullptr, binding.getIfBound());

    const auto* value = binding.getOrBind([&]() { return std::make_unique<CountedBinding>(3, destroyed); });
    ASSERT_NE(nullptr, value);
    ASSERT_EQ(3, value->value);
}

TEST(LazyJavaBinding, releasesBindingOnDestruction) {
    std::atomic<int> destroyed{0};
    {
        LazyJavaBinding<CountedBinding> binding;
        binding.getOrBind([&]() { return std::make_unique<CountedBinding>(1, destroyed); });
    }
    ASSERT_EQ(1, destroyed);
}

TEST(LazyJavaBinding, reentrantFirstUseFromBuildIsAllowed) {
    // A static initializer run by the build can marshall the same type again on the same thread.
    std::atomic<int> destroyed{0};
    LazyJavaBinding<CountedBinding> binding;
    const CountedBinding* inner = nullptr;

    const auto* outer = binding.getOrBind([&]() {
        inner = binding.getOrBind([&]() { return std::make_unique<CountedBinding>(1, destroyed); });
        return std::make_unique<CountedBinding>(2, destroyed);
    });

    // The nested build published first, so the outer one is dropped and both see the same value.
    ASSERT_EQ(inner, outer);
    ASSERT_EQ(1, outer->value);
    ASSERT_EQ(1, destroyed);
}

TEST(LazyJavaBinding, concurrentFirstUsesPublishOneValueAndDropTheRest) {
    constexpr int kThreads = 16;
    constexpr int kIterations = 200;

    for (int iteration = 0; iteration < kIterations; iteration++) {
        std::atomic<int> destroyed{0};
        std::atomic<int> builds{0};
        std::atomic<bool> start{false};
        std::vector<const CountedBinding*> results(kThreads, nullptr);

        {
            LazyJavaBinding<CountedBinding> binding;
            std::vector<std::thread> threads;
            threads.reserve(kThreads);
            for (int i = 0; i < kThreads; i++) {
                threads.emplace_back([&, i]() {
                    while (!start.load()) {
                        std::this_thread::yield();
                    }
                    results[i] = binding.getOrBind([&]() {
                        auto value = ++builds;
                        return std::make_unique<CountedBinding>(value, destroyed);
                    });
                });
            }
            start = true;
            for (auto& thread : threads) {
                thread.join();
            }

            const auto* published = binding.getIfBound();
            ASSERT_NE(nullptr, published);
            for (const auto* result : results) {
                ASSERT_EQ(published, result);
            }
            // Every build but the published one was freed right away.
            ASSERT_EQ(builds.load() - 1, destroyed.load());
        }
        ASSERT_EQ(builds.load(), destroyed.load());
    }
}

} // namespace ValdiTest
