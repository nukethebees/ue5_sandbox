#include <ioj/memory/scratch_memory.h>
#include <ioj/parallel_for.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace ioj::memory::tests {
TEST(ScratchMemoryTest, IndexedAllocationsAreDisjointAndSurviveTheJoin) {
    constexpr std::uint32_t block_count{256};
    constexpr std::size_t block_size{64};
    auto const worker_count{parallel_worker_count()};
    ASSERT_GE(worker_count, 2u);
    ScratchMemory scratch{worker_count};
    EXPECT_NE(&scratch.coordinator(), &scratch.worker(0));
    EXPECT_NE(&scratch.worker(0), &scratch.worker(1));

    auto* const first{scratch.coordinator().allocate(block_size, alignof(std::max_align_t))};
    std::array<std::byte*, block_count> blocks{};
    parallel_for(block_count, [&](std::uint32_t const begin, std::uint32_t const end) {
        auto& worker{scratch.worker(current_worker_index())};
        for (auto i{begin}; i < end; ++i) {
            blocks[i] =
                static_cast<std::byte*>(worker.allocate(block_size, alignof(std::max_align_t)));
            std::fill_n(blocks[i], block_size, static_cast<std::byte>(i));
        }
    });

    for (std::uint32_t i{}; i < block_count; ++i) {
        auto* const block{blocks[i]};
        ASSERT_NE(block, nullptr);
        EXPECT_TRUE(std::all_of(block, block + block_size, [i](std::byte const value) {
            return value == static_cast<std::byte>(i);
        }));
    }

    std::ranges::sort(blocks);
    for (std::uint32_t i{1}; i < block_count; ++i) {
        EXPECT_LE(blocks[i - 1] + block_size, blocks[i]);
    }

    scratch.reset();
    // Whichever slot runs first must acquire the former coordinator's pages.
    void* reused{};
    parallel_for(1u, [&](auto, auto) {
        reused =
            scratch.worker(current_worker_index()).allocate(block_size, alignof(std::max_align_t));
    });
    EXPECT_EQ(reused, first);
}

TEST(ScratchMemoryTest, PhaseResetsReuseStorageWithoutDisturbingTickData) {
    auto const worker_count{parallel_worker_count()};
    ScratchMemory tick{worker_count};
    ScratchMemory phase{worker_count};
    auto* const tick_data{
        static_cast<std::byte*>(tick.coordinator().allocate(1, alignof(std::max_align_t)))};
    *tick_data = std::byte{0x42};

    auto* const first{phase.coordinator().allocate(1, alignof(std::max_align_t))};
    for (std::uint32_t i{}; i < 3; ++i) {
        phase.reset();
        auto* const phase_data{
            static_cast<std::byte*>(phase.coordinator().allocate(1, alignof(std::max_align_t)))};
        EXPECT_EQ(phase_data, first);
        *phase_data = static_cast<std::byte>(i);
        EXPECT_EQ(*tick_data, std::byte{0x42});
    }

    tick.reset();
    EXPECT_EQ(tick.coordinator().allocate(1, alignof(std::max_align_t)), tick_data);
}

TEST(ScratchMemoryDeathTest, RejectsIndicesOutsideTheWorkerSet) {
    ScratchMemory scratch{2};
    EXPECT_DEATH(scratch.worker(2), "worker index out of bounds");
    EXPECT_DEATH(scratch.worker(std::numeric_limits<std::uint32_t>::max()),
                 "worker index out of bounds");
}
}
