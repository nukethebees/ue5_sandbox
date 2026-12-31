#include <ioj/memory/page_count.h>
#include <ioj/memory/virtual_region.h>

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <limits>
#include <utility>

namespace ioj::memory::tests {
TEST(VirtualRegionTest, LazilyReservesAndCommitsIndependentPrefixes) {
    constexpr auto unit{VirtualRegion::pages_per_commitment.value};
    VirtualRegion first{PageCount{2 * unit + 1}};
    VirtualRegion second;
    EXPECT_EQ(first.capacity_pages().value, 3 * unit);
    EXPECT_EQ(second.capacity_pages().value * os_page_size, 1u << 30);
    EXPECT_EQ(first.data(), nullptr);
    EXPECT_EQ(second.data(), nullptr);

    EXPECT_TRUE(first.ensure_committed(0));
    EXPECT_EQ(first.data(), nullptr);
    EXPECT_FALSE(first.ensure_committed(3 * unit + 1));
    EXPECT_FALSE(
        first.ensure_committed(std::numeric_limits<PageCount>::max().value + std::size_t{1}));
    EXPECT_EQ(first.data(), nullptr);
    EXPECT_EQ(first.committed_pages().value, 0u);

    ASSERT_TRUE(first.ensure_committed(1));
    auto* const base{first.data()};
    ASSERT_NE(base, nullptr);
    EXPECT_EQ(reinterpret_cast<std::uintptr_t>(base) % commitment_granularity, 0u);
    base[0] = std::byte{0x12};
    EXPECT_TRUE(first.ensure_committed(unit));
    EXPECT_EQ(first.committed_pages().value, unit);
    EXPECT_EQ(second.committed_pages().value, 0u);

    ASSERT_TRUE(second.ensure_committed(2));
    ASSERT_NE(second.data(), nullptr);
    EXPECT_EQ(reinterpret_cast<std::uintptr_t>(second.data()) % commitment_granularity, 0u);
    second.data()[0] = std::byte{0x34};

    first.unchecked_ensure_committed(PageCount{unit + 1});
    ASSERT_EQ(first.data(), base);
    EXPECT_EQ(first.committed_pages().value, 2 * unit);
    first.data()[commitment_granularity] = std::byte{0x45};
    EXPECT_TRUE(first.ensure_committed(unit + 2));
    EXPECT_EQ(first.committed_pages().value, 2 * unit);

    ASSERT_TRUE(first.ensure_committed(2 * unit + 1));
    ASSERT_EQ(first.data(), base);
    auto const last_byte{3 * commitment_granularity - 1};
    first.data()[last_byte] = std::byte{0x56};

    EXPECT_TRUE(first.ensure_committed(3 * unit));
    EXPECT_TRUE(first.ensure_committed(1));
    EXPECT_FALSE(first.ensure_committed(3 * unit + 1));
    EXPECT_EQ(first.committed_pages().value, 3 * unit);
    EXPECT_EQ(first.data()[0], std::byte{0x12});
    EXPECT_EQ(first.data()[commitment_granularity], std::byte{0x45});
    EXPECT_EQ(first.data()[last_byte], std::byte{0x56});
    EXPECT_EQ(second.committed_pages().value, unit);
    EXPECT_EQ(second.data()[0], std::byte{0x34});
}

TEST(VirtualRegionTest, TransfersOwnershipAndReusesSources) {
    constexpr auto unit{VirtualRegion::pages_per_commitment.value};
    VirtualRegion source{PageCount{unit + 1}};
    ASSERT_TRUE(source.ensure_committed(1));
    auto* const base{source.data()};
    base[0] = std::byte{0x78};

    auto moved{std::move(source)};
    EXPECT_EQ(source.data(), nullptr);
    EXPECT_EQ(source.committed_pages().value, 0u);
    EXPECT_EQ(source.capacity_pages().value, 2 * unit);
    ASSERT_TRUE(source.ensure_committed(unit + 1));
    EXPECT_EQ(source.committed_pages().value, 2 * unit);
    EXPECT_NE(source.data(), base);
    EXPECT_EQ(moved.data(), base);
    EXPECT_EQ(moved.committed_pages().value, unit);

    VirtualRegion destination;
    ASSERT_TRUE(destination.ensure_committed(1));
    destination = std::move(moved);
    EXPECT_EQ(moved.data(), nullptr);
    EXPECT_EQ(moved.committed_pages().value, 0u);
    EXPECT_EQ(moved.capacity_pages().value, 2 * unit);
    ASSERT_TRUE(moved.ensure_committed(1));
    EXPECT_NE(moved.data(), base);

    auto& alias{destination};
    destination = std::move(alias);
    ASSERT_EQ(destination.data(), base);
    EXPECT_EQ(destination.capacity_pages().value, 2 * unit);
    EXPECT_EQ(destination.committed_pages().value, unit);
    EXPECT_EQ(destination.data()[0], std::byte{0x78});
    EXPECT_TRUE(destination.ensure_committed(unit + 1));
    EXPECT_EQ(destination.committed_pages().value, 2 * unit);
}

TEST(VirtualRegionDeathTest, RejectsUnrepresentableRoundedCapacity) {
    constexpr auto maximum{VirtualRegion::max_capacity_pages.value};
    static_assert(maximum == std::numeric_limits<PageCount>::max().value -
                                 (VirtualRegion::pages_per_commitment.value - 1));
    VirtualRegion region{PageCount{maximum}};
    EXPECT_EQ(region.capacity_pages().value, maximum);
    EXPECT_EQ(region.committed_pages().value, 0u);
    EXPECT_EQ(region.data(), nullptr);
    EXPECT_DEATH(VirtualRegion{PageCount{maximum + 1}}, "VirtualRegion page count overflows");
}
}
