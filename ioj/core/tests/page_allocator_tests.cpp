#include <ioj/memory/page_allocator.h>
#include <ioj/memory/virtual_region.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <barrier>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <thread>

namespace ioj::memory::tests {
TEST(PageAllocatorTest, ClaimsAdjacentPagesAcrossCommitmentsAndReusesThemAfterReset) {
    PageAllocator pages;
    auto* const first{pages.allocate_pages(1)};
    EXPECT_EQ(reinterpret_cast<std::uintptr_t>(first) % os_page_size, 0u);
    first[0] = std::byte{0x12};

    auto* const next{pages.allocate_pages(VirtualRegion::pages_per_commitment.value)};
    ASSERT_EQ(next, first + os_page_size);
    next[0] = std::byte{0x34};
    next[commitment_granularity - 1] = std::byte{0x56};

    EXPECT_EQ(first[0], std::byte{0x12});
    EXPECT_EQ(next[0], std::byte{0x34});
    EXPECT_EQ(next[commitment_granularity - 1], std::byte{0x56});

    pages.reset();
    EXPECT_EQ(pages.allocate_pages(VirtualRegion::pages_per_commitment.value + 1), first);
}

TEST(PageAllocatorTest, ConcurrentClaimsAreDisjointAndRetainTheirContents) {
    struct Run {
        std::byte* start;
        std::size_t bytes;
        std::byte marker;
    };

    constexpr std::size_t thread_count{4};
    constexpr std::size_t runs_per_thread{16};
    PageAllocator pages;
    std::array<Run, thread_count * runs_per_thread> runs{};
    std::array<std::thread, thread_count> threads;
    std::barrier start{thread_count};

    for (std::size_t i{}; i < thread_count; ++i) {
        threads[i] = std::thread{[&, i] {
            start.arrive_and_wait();
            for (std::size_t j{}; j < runs_per_thread; ++j) {
                auto const index{i * runs_per_thread + j};
                auto const count{1 + index % 5};
                auto& run{runs[index]};
                run = {pages.allocate_pages(count),
                       count * os_page_size,
                       static_cast<std::byte>(index + 1)};
                std::fill_n(run.start, run.bytes, run.marker);
            }
        }};
    }

    for (auto& thread : threads) {
        thread.join();
    }

    std::ranges::sort(runs, {}, &Run::start);
    auto* expected{runs.front().start};
    for (auto const& run : runs) {
        EXPECT_EQ(run.start, expected);
        EXPECT_TRUE(std::all_of(run.start, run.start + run.bytes, [&](std::byte const value) {
            return value == run.marker;
        }));
        expected = run.start + run.bytes;
    }
}

TEST(PageAllocatorDeathTest, RejectsEmptyAndUnsatisfiableRunsBeforeCommitment) {
    PageAllocator pages;
    EXPECT_DEATH(static_cast<void>(pages.allocate_pages(0)), "positive page count");

    constexpr auto capacity{(16ull << 30) / os_page_size};
    ASSERT_NE(pages.allocate_pages(1), nullptr);
    EXPECT_DEATH(static_cast<void>(pages.allocate_pages(capacity)), "reservation exhausted");
    EXPECT_DEATH(static_cast<void>(pages.allocate_pages(std::numeric_limits<std::size_t>::max())),
                 "reservation exhausted");
}
}
