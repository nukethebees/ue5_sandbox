#include <ioj/constrained_numbers.h>
#include <ioj/memory/virtual_region.h>

#include <gtest/gtest.h>

#include <cstddef>
#include <limits>
#include <utility>

namespace ioj::memory::tests {
TEST(VirtualRegionTest, LazilyReservesAndCommitsIndependentPrefixes) {
    VirtualRegion first{Positive<VirtualRegion::PageCount>{3}};
    VirtualRegion second;
    EXPECT_EQ(first.capacity_pages(), 3u);
    EXPECT_EQ(second.capacity_pages() * os_page_size, 1u << 30);
    EXPECT_EQ(first.data(), nullptr);
    EXPECT_EQ(second.data(), nullptr);

    EXPECT_TRUE(first.ensure_committed(0));
    EXPECT_EQ(first.data(), nullptr);
    EXPECT_FALSE(first.ensure_committed(4));
    EXPECT_FALSE(first.ensure_committed(std::numeric_limits<VirtualRegion::PageCount>::max() +
                                        std::size_t{1}));
    EXPECT_EQ(first.data(), nullptr);
    EXPECT_EQ(first.committed_pages(), 0u);

    ASSERT_TRUE(first.ensure_committed(1));
    auto* const base{first.data()};
    ASSERT_NE(base, nullptr);
    base[0] = std::byte{0x12};
    EXPECT_EQ(first.committed_pages(), 1u);
    EXPECT_EQ(second.committed_pages(), 0u);

    ASSERT_TRUE(second.ensure_committed(2));
    ASSERT_NE(second.data(), nullptr);
    second.data()[0] = std::byte{0x34};
    ASSERT_TRUE(first.unchecked_ensure_committed(2));
    ASSERT_EQ(first.data(), base);
    EXPECT_EQ(first.committed_pages(), 2u);
    first.data()[os_page_size] = std::byte{0x45};

    ASSERT_TRUE(first.ensure_committed(3));
    ASSERT_EQ(first.data(), base);
    auto const last_byte{3 * os_page_size - 1};
    first.data()[last_byte] = std::byte{0x56};

    EXPECT_TRUE(first.ensure_committed(3));
    EXPECT_TRUE(first.ensure_committed(1));
    EXPECT_FALSE(first.ensure_committed(4));
    EXPECT_EQ(first.committed_pages(), 3u);
    EXPECT_EQ(first.data()[0], std::byte{0x12});
    EXPECT_EQ(first.data()[os_page_size], std::byte{0x45});
    EXPECT_EQ(first.data()[last_byte], std::byte{0x56});
    EXPECT_EQ(second.committed_pages(), 2u);
    EXPECT_EQ(second.data()[0], std::byte{0x34});
}

TEST(VirtualRegionTest, TransfersOwnershipAndReusesSources) {
    VirtualRegion source{Positive<VirtualRegion::PageCount>{2}};
    ASSERT_TRUE(source.ensure_committed(1));
    auto* const base{source.data()};
    base[0] = std::byte{0x78};

    auto moved{std::move(source)};
    EXPECT_EQ(source.data(), nullptr);
    EXPECT_EQ(source.committed_pages(), 0u);
    EXPECT_EQ(source.capacity_pages(), 2u);
    ASSERT_TRUE(source.ensure_committed(2));
    EXPECT_NE(source.data(), base);
    EXPECT_EQ(moved.data(), base);
    EXPECT_EQ(moved.committed_pages(), 1u);

    VirtualRegion destination;
    ASSERT_TRUE(destination.ensure_committed(1));
    destination = std::move(moved);
    EXPECT_EQ(moved.data(), nullptr);
    EXPECT_EQ(moved.committed_pages(), 0u);
    EXPECT_EQ(moved.capacity_pages(), 2u);
    ASSERT_TRUE(moved.ensure_committed(1));
    EXPECT_NE(moved.data(), base);

    auto& alias{destination};
    destination = std::move(alias);
    ASSERT_EQ(destination.data(), base);
    EXPECT_EQ(destination.capacity_pages(), 2u);
    EXPECT_EQ(destination.committed_pages(), 1u);
    EXPECT_EQ(destination.data()[0], std::byte{0x78});
    EXPECT_TRUE(destination.ensure_committed(2));
}
}
