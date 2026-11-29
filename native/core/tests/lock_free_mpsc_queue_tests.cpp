#include <ioj/lock_free_mpsc_queue.h>

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <thread>
#include <vector>

namespace {
using InitResult = ioj::ELockFreeMPSCQueueInitResult;
using EnqueueResult = ioj::ELockFreeMPSCQueueEnqueueResult;

struct TrackedValue {
    explicit TrackedValue(std::int32_t const value)
        : value{value} {
        ++live_count;
    }

    TrackedValue(TrackedValue&& other) noexcept
        : value{other.value} {
        ++live_count;
        other.value = -1;
    }

    ~TrackedValue() { --live_count; }

    TrackedValue(TrackedValue const&) = delete;
    auto operator=(TrackedValue const&) -> TrackedValue& = delete;
    auto operator=(TrackedValue&&) -> TrackedValue& = delete;

    std::int32_t value{};
    inline static std::int32_t live_count{};
};

TEST(NativeCoreLockFreeMpscQueue, ReportsCapacityAndReusesBuffers) {
    ioj::LockFreeMPSCQueue<std::int32_t> queue;

    EXPECT_EQ(queue.enqueue(1), EnqueueResult::Uninitialised);
    EXPECT_EQ(queue.init(2), InitResult::Success);
    EXPECT_EQ(queue.enqueue(10), EnqueueResult::Success);
    EXPECT_EQ(queue.enqueue(20), EnqueueResult::Success);
    EXPECT_EQ(queue.enqueue(30), EnqueueResult::Full);

    auto first{queue.swap_and_consume()};
    ASSERT_EQ(first.size(), 2u);
    EXPECT_EQ(first[0], 10);
    EXPECT_EQ(first[1], 20);

    EXPECT_EQ(queue.enqueue(30), EnqueueResult::Success);
    auto second{queue.swap_and_consume()};
    ASSERT_EQ(second.size(), 1u);
    EXPECT_EQ(second[0], 30);
}

TEST(NativeCoreLockFreeMpscQueue, AcceptsMultipleConcurrentProducers) {
    constexpr std::int32_t producer_count{4};
    constexpr std::int32_t values_per_producer{128};
    ioj::LockFreeMPSCQueue<std::int32_t> queue;
    ASSERT_EQ(queue.init(producer_count * values_per_producer), InitResult::Success);

    std::vector<std::thread> producers;
    for (std::int32_t producer{}; producer < producer_count; ++producer) {
        producers.emplace_back([&, producer] {
            for (std::int32_t value{}; value < values_per_producer; ++value) {
                auto const encoded{producer * values_per_producer + value};
                EXPECT_EQ(queue.enqueue(encoded), EnqueueResult::Success);
            }
        });
    }
    for (auto& producer : producers) {
        producer.join();
    }

    auto values{queue.swap_and_consume()};
    ASSERT_EQ(values.size(), static_cast<std::size_t>(producer_count * values_per_producer));
    std::array<bool, producer_count * values_per_producer> seen{};
    for (auto const value : values) {
        ASSERT_GE(value, 0);
        ASSERT_LT(value, seen.size());
        EXPECT_FALSE(seen[value]) << "Duplicate payload " << value;
        seen[value] = true;
    }
}

TEST(NativeCoreLockFreeMpscQueue, SupportsZeroCapacityAndDestroysRotatedBuffers) {
    ioj::LockFreeMPSCQueue<std::int32_t> empty;
    EXPECT_EQ(empty.init(0), InitResult::Success);
    EXPECT_FALSE(empty.is_initialised());

    EXPECT_EQ(TrackedValue::live_count, 0);
    {
        ioj::LockFreeMPSCQueue<TrackedValue> queue;
        ASSERT_EQ(queue.init(2), InitResult::Success);
        ASSERT_EQ(queue.enqueue(10), EnqueueResult::Success);
        ASSERT_EQ(queue.enqueue(20), EnqueueResult::Success);
        EXPECT_EQ(queue.enqueue(30), EnqueueResult::Full);

        auto const first{queue.swap_and_consume()};
        ASSERT_EQ(first.size(), 2u);
        ASSERT_EQ(queue.enqueue(30), EnqueueResult::Success);
        auto const second{queue.swap_and_consume()};
        ASSERT_EQ(second.size(), 1u);
        EXPECT_EQ(second[0].value, 30);
    }
    EXPECT_EQ(TrackedValue::live_count, 0);
}

}
