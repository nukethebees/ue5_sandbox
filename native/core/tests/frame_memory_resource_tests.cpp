#include <ioj/frame_array.h>
#include <ioj/frame_memory_resource.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <memory_resource>
#include <new>
#include <span>
#include <stdexcept>
#include <thread>
#include <vector>

namespace native_core_frame_memory_resource_tests {
struct alignas(256) OverAlignedValue {
    std::uint64_t value{};
};

struct TrackedValue {
    TrackedValue() { ++live_count; }
    TrackedValue(TrackedValue const&) { ++live_count; }
    TrackedValue(TrackedValue&&) noexcept { ++live_count; }
    ~TrackedValue() { --live_count; }

    inline static std::int32_t live_count{};
};

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-bool-member"
#endif
class CountingResource final : public std::pmr::memory_resource {
  public:
    std::uint64_t allocation_count{};
    std::uint64_t deallocation_count{};
    bool fail_allocations{};
  private:
    auto do_allocate(std::size_t const bytes, std::size_t const alignment) -> void* override {
        if (fail_allocations) {
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-exceptions"
#endif
            throw std::bad_alloc{};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
        }
        ++allocation_count;
        return std::pmr::new_delete_resource()->allocate(bytes, alignment);
    }

    void do_deallocate(void* const pointer,
                       std::size_t const bytes,
                       std::size_t const alignment) override {
        ++deallocation_count;
        std::pmr::new_delete_resource()->deallocate(pointer, bytes, alignment);
    }

    auto do_is_equal(std::pmr::memory_resource const& other) const noexcept -> bool override {
        return this == &other;
    }
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
TEST(NativeCoreFrameMemoryResource, AlignsAllocationsIncludingZeroSizedRequests) {
    ioj::FrameMemoryResource resource{4096};

    auto* const byte{resource.allocate(1, 1)};
    auto* const aligned{resource.allocate(sizeof(OverAlignedValue), alignof(OverAlignedValue))};
    auto* const zero_size{resource.allocate(0, 64)};

    EXPECT_TRUE(resource.owns(byte));
    EXPECT_TRUE(resource.owns(aligned));
    EXPECT_TRUE(resource.owns(zero_size));
    EXPECT_EQ(reinterpret_cast<std::uintptr_t>(aligned) % alignof(OverAlignedValue), 0);
    EXPECT_EQ(reinterpret_cast<std::uintptr_t>(zero_size) % 64, 0);
    EXPECT_GT(resource.stats().current_padding_bytes, 0);

    resource.deallocate(zero_size, 0, 64);
    resource.deallocate(aligned, sizeof(OverAlignedValue), alignof(OverAlignedValue));
    resource.deallocate(byte, 1, 1);
}

TEST(NativeCoreFrameMemoryResource, RetainsAlignedGrowthBlocksAcrossScopesAndFrames) {
    CountingResource upstream;
    {
        ioj::FrameMemoryResource resource{64, upstream};
        void* previous{};
        for (int tick{}; tick < 2; ++tick) {
            for (int phase{}; phase < 2; ++phase) {
                ioj::FrameScratchScope scope{resource};
                auto* const allocation{resource.allocate(128, 256)};
                EXPECT_TRUE(resource.owns(allocation));
                EXPECT_EQ(reinterpret_cast<std::uintptr_t>(allocation) % 256, 0);
                if (previous) {
                    EXPECT_EQ(allocation, previous);
                }
                previous = allocation;
                auto const stats{resource.stats()};
                EXPECT_EQ(stats.growth_count, 1);
                EXPECT_EQ(stats.capacity_bytes, 192);
                EXPECT_EQ(stats.current_claimed_bytes, 128);
                EXPECT_FALSE(resource.try_reclaim());
                resource.deallocate(allocation, 128, 256);
            }

            resource.reset();
            EXPECT_EQ(resource.stats().last_frame_claimed_bytes, 128);
            EXPECT_EQ(resource.stats().last_frame_payload_bytes, 256);
            EXPECT_EQ(upstream.allocation_count, 2);
            EXPECT_EQ(upstream.deallocation_count, 0);
        }
    }
    EXPECT_EQ(upstream.deallocation_count, 2);
}

TEST(NativeCoreFrameMemoryResource, RecordsSuccessfulGrowthAtExactBoundary) {
    CountingResource upstream;
    ioj::FrameMemoryResource resource{256, upstream};
    auto* const exact{resource.allocate(256, 1)};

    upstream.fail_allocations = true;
    EXPECT_THROW(static_cast<void>(resource.allocate(1, 1)), std::bad_alloc);
    auto const unchanged{resource.stats()};
    EXPECT_EQ(unchanged.growth_count, 0);
    EXPECT_EQ(unchanged.capacity_bytes, 256);
    EXPECT_EQ(unchanged.outstanding_allocation_count, 1);

    upstream.fail_allocations = false;
    auto* const additional{resource.allocate(1, 1)};
    EXPECT_TRUE(resource.owns(additional));
    resource.deallocate(additional, 1, 1);

    resource.deallocate(exact, 256, 1);
    resource.reset();
    auto const reset{resource.stats()};
    EXPECT_EQ(reset.current_claimed_bytes, 0);
    EXPECT_EQ(reset.growth_count, 1);
    EXPECT_EQ(reset.capacity_bytes, 512);
    EXPECT_EQ(reset.last_frame_claimed_bytes, 257);
    EXPECT_EQ(reset.last_frame_payload_bytes, 257);
    EXPECT_EQ(reset.last_frame_root_claim_count, 2);
}

TEST(NativeCoreFrameMemoryResource, ReclaimsPhasesWhilePreservingFrameTotals) {
    ioj::FrameMemoryResource resource{512};

    auto* const first{resource.allocate(128, 16)};
    resource.deallocate(first, 128, 16);
    ASSERT_TRUE(resource.try_reclaim());

    auto* const second{resource.allocate(64, 16)};
    resource.deallocate(second, 64, 16);
    auto const current{resource.stats()};
    EXPECT_EQ(current.current_claimed_bytes, 64);
    EXPECT_EQ(current.current_frame_peak_claimed_bytes, 128);
    EXPECT_EQ(current.current_payload_bytes, 192);
    EXPECT_EQ(current.current_root_claim_count, 2);

    resource.reset();
    auto const reset{resource.stats()};
    EXPECT_EQ(reset.last_frame_claimed_bytes, 128);
    EXPECT_EQ(reset.last_frame_payload_bytes, 192);
    EXPECT_EQ(reset.last_frame_root_claim_count, 2);
}

TEST(NativeCoreFrameMemoryResource, MakesConcurrentNonOverlappingClaims) {
    constexpr std::int32_t thread_count{8};
    constexpr std::int32_t allocations_per_thread{64};
    constexpr std::size_t allocation_bytes{37};

    struct Allocation {
        std::byte* pointer{};
        std::size_t bytes{};
    };

    ioj::FrameMemoryResource resource{1024};
    std::array<std::vector<Allocation>, thread_count> thread_allocations;
    std::vector<std::thread> threads;
    threads.reserve(thread_count);

    for (std::int32_t thread_index{}; thread_index < thread_count; ++thread_index) {
        threads.emplace_back([thread_index, &resource, &thread_allocations] {
            auto& allocations{thread_allocations[thread_index]};
            allocations.reserve(allocations_per_thread);
            for (std::int32_t allocation_index{}; allocation_index < allocations_per_thread;
                 ++allocation_index) {
                auto* const pointer{static_cast<std::byte*>(
                    resource.allocate(allocation_bytes, alignof(std::uint64_t)))};
                std::memset(pointer, thread_index + 1, allocation_bytes);
                allocations.push_back({pointer, allocation_bytes});
            }
        });
    }
    for (auto& thread : threads) {
        thread.join();
    }

    std::vector<Allocation> allocations;
    allocations.reserve(thread_count * allocations_per_thread);
    for (auto const& thread_values : thread_allocations) {
        allocations.insert(allocations.end(), thread_values.begin(), thread_values.end());
    }
    std::ranges::sort(allocations, {}, [](Allocation const& allocation) {
        return reinterpret_cast<std::uintptr_t>(allocation.pointer);
    });

    for (std::size_t index{}; index < allocations.size(); ++index) {
        if (index > 0) {
            EXPECT_LE(reinterpret_cast<std::uintptr_t>(allocations[index - 1].pointer) +
                          allocations[index - 1].bytes,
                      reinterpret_cast<std::uintptr_t>(allocations[index].pointer));
        }
    }

    EXPECT_GT(resource.stats().growth_count, 0);
    EXPECT_EQ(resource.stats().outstanding_allocation_count, allocations.size());
    for (Allocation const allocation : allocations) {
        resource.deallocate(allocation.pointer, allocation.bytes, alignof(std::uint64_t));
    }
    EXPECT_EQ(resource.stats().outstanding_allocation_count, 0);
}

TEST(NativeCoreFrameMemoryResource, TracksFrameArraysWithoutDefaultResourceFallback) {
    ASSERT_EQ(TrackedValue::live_count, 0);
    CountingResource fallback;
    auto* const previous_default{std::pmr::set_default_resource(&fallback)};
    {
        ioj::FrameMemoryResource resource{4096, *std::pmr::new_delete_resource()};
        {
            ioj::FrameArray<TrackedValue> values{&resource};
            values.reserve(4);
            values.emplace();
            values.emplace();
            EXPECT_EQ(TrackedValue::live_count, 2);
        }
        EXPECT_EQ(TrackedValue::live_count, 0);
        EXPECT_EQ(resource.stats().outstanding_allocation_count, 0);
        resource.reset();
    }
    std::pmr::set_default_resource(previous_default);

    EXPECT_EQ(fallback.allocation_count, 0);
}

TEST(NativeCoreFrameMemoryResource, ScratchScopesReclaimAndCleanUpDuringExceptions) {
    ioj::FrameMemoryResource resource{4096};
    void* first{};
    {
        ioj::FrameScratchScope scope{resource};
        first = resource.allocate(128, 16);
        resource.deallocate(first, 128, 16);
    }
    EXPECT_EQ(resource.stats().current_claimed_bytes, 0);

    {
        ioj::FrameScratchScope scope{resource};
        auto* const reused{resource.allocate(64, 16)};
        EXPECT_EQ(reused, first);
        resource.deallocate(reused, 64, 16);
    }

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-exceptions"
#endif
    try {
        ioj::FrameScratchScope scope{resource};
        ioj::FrameArray<std::int32_t> values{&resource};
        values.set_num(16);
        throw 7;
    } catch (std::int32_t const value) {
        EXPECT_EQ(value, 7);
    }
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

    auto const stats{resource.stats()};
    EXPECT_EQ(stats.current_claimed_bytes, 0);
    EXPECT_EQ(stats.outstanding_allocation_count, 0);
    EXPECT_GT(stats.current_frame_peak_claimed_bytes, 0);
}

TEST(NativeCoreFrameMemoryResource, RefusesReclaimWithOutstandingAllocationsAndValidatesCapacity) {
    ioj::FrameMemoryResource resource{4096};
    auto* const allocation{resource.allocate(64, 16)};

    EXPECT_FALSE(resource.try_reclaim());
    resource.deallocate(allocation, 64, 16);
    EXPECT_TRUE(resource.try_reclaim());

    EXPECT_THROW((ioj::FrameMemoryResource{0}), std::invalid_argument);
}
}
