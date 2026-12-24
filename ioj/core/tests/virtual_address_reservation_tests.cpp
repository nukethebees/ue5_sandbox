#include <ioj/constrained_numbers.h>
#include <ioj/memory/virtual_address_reservation.h>
#include <ioj/memory/virtual_regions.h>

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <limits>
#include <utility>

namespace ioj::memory::tests {
using InitResult = VirtualAddressReservation::InitResult;

TEST(VirtualAddressReservationTest, RejectsZeroAndAllowsRetry) {
    VirtualAddressReservation reservation;
    EXPECT_EQ(reservation.capacity_pages(), 0u);

    EXPECT_EQ(reservation.initialise(0), InitResult::Failure);
    EXPECT_EQ(reservation.capacity_pages(), 0u);

    ASSERT_EQ(reservation.initialise(4), InitResult::Success);
    EXPECT_EQ(reservation.capacity_pages(), 4u);
}

TEST(VirtualAddressReservationTest, RejectsOverflowAndAllowsRetry) {
    VirtualAddressReservation reservation;
    auto const overflowing_pages{std::numeric_limits<std::size_t>::max() / page_size() + 2};

    EXPECT_EQ(reservation.initialise(overflowing_pages), InitResult::Failure);
    EXPECT_EQ(reservation.capacity_pages(), 0u);

    ASSERT_EQ(reservation.initialise(4), InitResult::Success);
    EXPECT_EQ(reservation.capacity_pages(), 4u);
}

TEST(VirtualAddressReservationTest, PreservesExistingReservation) {
    VirtualAddressReservation reservation;
    ASSERT_EQ(reservation.initialise(4), InitResult::Success);
    EXPECT_EQ(reservation.capacity_pages(), 4u);

    EXPECT_EQ(reservation.initialise(8), InitResult::AlreadyInitialised);
    EXPECT_EQ(reservation.capacity_pages(), 4u);
}

TEST(VirtualAddressReservationTest, AssignsContiguousRegionsAcrossRequests) {
    VirtualAddressReservation reservation;
    ASSERT_EQ(reservation.initialise(6), InitResult::Success);

    auto large{reservation.request_regions(Positive<VirtualRegions::PageCount>{2},
                                           Positive<std::uint32_t>{2})};
    EXPECT_EQ(large.remaining(), 2u);
    auto const first{large.claim_next()};
    EXPECT_EQ(large.remaining(), 1u);

    auto small{reservation.request_regions(Positive<VirtualRegions::PageCount>{1},
                                           Positive<std::uint32_t>{2})};
    auto const third{small.claim_next()};
    auto const second{large.claim_next()};
    auto const fourth{small.claim_next()};
    EXPECT_EQ(large.remaining(), 0u);
    EXPECT_EQ(small.remaining(), 0u);

    EXPECT_EQ(first.capacity_pages(), 2u);
    EXPECT_EQ(second.capacity_pages(), 2u);
    EXPECT_EQ(third.capacity_pages(), 1u);
    EXPECT_EQ(fourth.capacity_pages(), 1u);
    EXPECT_EQ(first.committed_pages(), 0u);
    EXPECT_EQ(third.committed_pages(), 0u);

    auto const page_bytes{page_size()};
    ASSERT_NE(first.data(), nullptr);
    EXPECT_EQ(second.data(), first.data() + 2 * page_bytes);
    EXPECT_EQ(third.data(), first.data() + 4 * page_bytes);
    EXPECT_EQ(fourth.data(), first.data() + 5 * page_bytes);
}

TEST(VirtualAddressReservationTest, CommitsIndependentPrefixesWithoutShrinking) {
    VirtualAddressReservation reservation;
    ASSERT_EQ(reservation.initialise(6), InitResult::Success);
    auto regions{reservation.request_regions(Positive<VirtualRegions::PageCount>{3},
                                             Positive<std::uint32_t>{2})};
    auto first{regions.claim_next()};
    auto second{regions.claim_next()};

    ASSERT_TRUE(first.ensure_committed(0));
    EXPECT_EQ(first.committed_pages(), 0u);
    ASSERT_TRUE(first.ensure_committed(1));
    first.data()[0] = std::byte{0x12};
    EXPECT_EQ(first.committed_pages(), 1u);
    EXPECT_EQ(second.committed_pages(), 0u);

    ASSERT_TRUE(second.ensure_committed(2));
    second.data()[0] = std::byte{0x34};
    EXPECT_EQ(first.committed_pages(), 1u);

    ASSERT_TRUE(first.ensure_committed(3));
    auto const last_byte{3 * page_size() - 1};
    first.data()[last_byte] = std::byte{0x56};
    EXPECT_EQ(first.committed_pages(), 3u);
    EXPECT_EQ(first.data()[0], std::byte{0x12});

    EXPECT_TRUE(first.ensure_committed(3));
    EXPECT_TRUE(first.ensure_committed(1));
    EXPECT_EQ(first.committed_pages(), 3u);
    EXPECT_FALSE(first.ensure_committed(4));
    EXPECT_EQ(first.committed_pages(), 3u);
    EXPECT_EQ(first.data()[last_byte], std::byte{0x56});
    EXPECT_EQ(second.committed_pages(), 2u);
    EXPECT_EQ(second.data()[0], std::byte{0x34});
}

TEST(VirtualAddressReservationTest, MovesRemainingRegionsAndCommittedOwnership) {
    VirtualAddressReservation reservation;
    ASSERT_EQ(reservation.initialise(4), InitResult::Success);
    auto regions{reservation.request_regions(Positive<VirtualRegions::PageCount>{2},
                                             Positive<std::uint32_t>{2})};
    auto first{regions.claim_next()};

    auto remaining{std::move(regions)};
    EXPECT_EQ(regions.remaining(), 0u);
    ASSERT_EQ(remaining.remaining(), 1u);
    auto const second{remaining.claim_next()};
    EXPECT_EQ(second.data(), first.data() + 2 * page_size());
    EXPECT_EQ(second.capacity_pages(), 2u);

    ASSERT_TRUE(first.ensure_committed(1));
    auto* const base{first.data()};
    base[0] = std::byte{0x78};

    auto moved{std::move(first)};
    EXPECT_EQ(first.data(), nullptr);
    EXPECT_EQ(first.capacity_pages(), 0u);
    EXPECT_EQ(first.committed_pages(), 0u);
    EXPECT_FALSE(first.ensure_committed(0));

    ASSERT_EQ(moved.data(), base);
    EXPECT_EQ(moved.capacity_pages(), 2u);
    EXPECT_EQ(moved.committed_pages(), 1u);
    EXPECT_EQ(moved.data()[0], std::byte{0x78});
    ASSERT_TRUE(moved.ensure_committed(2));
    EXPECT_EQ(moved.committed_pages(), 2u);
}
}
