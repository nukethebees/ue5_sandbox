#include <ioj/memory/virtual_address_reservation.h>

#include <gtest/gtest.h>

#include <cstddef>
#include <limits>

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
}
