#include <ioj/memory/chunk_resource.h>
#include <ioj/memory/page_allocator.h>
#include <ioj/memory/virtual_region.h>

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <limits>

namespace ioj::memory::tests {
TEST(ChunkResourceTest, AlignsAllocationsAndConsumesOneByteForEmptyRequests) {
    PageAllocator pages;
    ChunkResource resource{pages};
    ChunkResource other{pages};
    EXPECT_TRUE(resource.is_equal(resource));
    EXPECT_FALSE(resource.is_equal(other));

    auto* const empty{static_cast<std::byte*>(resource.allocate(0, 1))};
    EXPECT_EQ(resource.allocate(1, 1), empty + 1);

    auto* const aligned{static_cast<std::byte*>(resource.allocate(64, 64))};
    EXPECT_EQ(reinterpret_cast<std::uintptr_t>(aligned) % 64, 0u);
    resource.deallocate(aligned, 64, 64);
    EXPECT_EQ(resource.allocate(1, 1), aligned + 64);
}

TEST(ChunkResourceTest, UsesTheLastByteBeforeRollingOverToANewChunk) {
    constexpr std::size_t chunk_size{1u << 20};
    PageAllocator pages;
    ChunkResource resource{pages};
    auto* const first{static_cast<std::byte*>(resource.allocate(chunk_size - 1, 1))};
    first[0] = std::byte{0x12};

    auto* const intervening{pages.allocate_pages(1)};
    auto* const last{static_cast<std::byte*>(resource.allocate(1, 1))};
    ASSERT_EQ(last, first + chunk_size - 1);
    *last = std::byte{0x34};

    auto* const next{static_cast<std::byte*>(resource.allocate(1, 1))};
    ASSERT_EQ(next, intervening + os_page_size);
    *next = std::byte{0x56};
    EXPECT_EQ(first[0], std::byte{0x12});
    EXPECT_EQ(*last, std::byte{0x34});
}

TEST(ChunkResourceTest, RetainsOversizedAlignedAllocationsAndUsesTheirTail) {
    constexpr std::size_t size{(1u << 20) + 1};
    constexpr auto alignment{2 * os_page_size};
    PageAllocator pages;
    ChunkResource resource{pages};
    auto* const first{static_cast<std::byte*>(resource.allocate(1, 1))};
    *first = std::byte{0x12};

    // Offset the next run by a page so alignment consumes part of the run.
    static_cast<void>(pages.allocate_pages(1));
    auto* const large{static_cast<std::byte*>(resource.allocate(size, alignment))};
    ASSERT_EQ(reinterpret_cast<std::uintptr_t>(large) % alignment, 0u);
    large[0] = std::byte{0x34};
    large[size - 1] = std::byte{0x56};
    EXPECT_EQ(resource.allocate(1, 1), large + size);

    auto* const next{static_cast<std::byte*>(resource.allocate(size, 1))};
    next[0] = std::byte{0x78};
    next[size - 1] = std::byte{0x9a};
    EXPECT_EQ(*first, std::byte{0x12});
    EXPECT_EQ(large[0], std::byte{0x34});
    EXPECT_EQ(large[size - 1], std::byte{0x56});
}

TEST(ChunkResourceDeathTest, RejectsOverflowAndUnsatisfiableSizesBeforeCommitment) {
    PageAllocator pages;
    ChunkResource resource{pages};
    constexpr auto maximum{std::numeric_limits<std::size_t>::max()};
    EXPECT_DEATH(static_cast<void>(resource.allocate(maximum, 2 * os_page_size)),
                 "allocation size overflows");
    EXPECT_DEATH(static_cast<void>(resource.allocate(maximum, 1)), "reservation exhausted");
}
}
