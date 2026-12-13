#include "ioj/countdown.h"
#include "ioj/periodic_tick_countdown.h"

#include <gtest/gtest.h>

#include <array>
#include <cstdint>

TEST(NativeCountdown, DecrementsAndPeriodicallyClamps) {
    std::array<std::int8_t, 3> counters{1, 0, -1};
    std::int8_t cleaner{1};

    ioj::tick_countdowns<std::int8_t>(counters, cleaner, 2);

    EXPECT_EQ(counters, (std::array<std::int8_t, 3>{0, 0, 0}));
    EXPECT_EQ(cleaner, 0);
}

TEST(NativeCountdown, PeriodicCountdownSaturatesAtZero) {
    std::array<std::int16_t, 3> counters{2, 5, 0};

    ioj::tick_periodic_countdowns<std::int16_t>(counters, 3);

    EXPECT_EQ(counters, (std::array<std::int16_t, 3>{0, 2, 0}));
}

TEST(NativePeriodicTickCountdown, UsesIndividualPeriods) {
    ioj::PeriodicTickCountdown8 countdown;
    countdown.add_started(ioj::Positive<std::int8_t>::make(2));
    countdown.add_started(ioj::Positive<std::int8_t>::make(4));

    countdown.tick(2);
    EXPECT_TRUE(countdown.try_consume(0));
    EXPECT_FALSE(countdown.try_consume(1));

    countdown.tick(2);
    EXPECT_TRUE(countdown.try_consume(0));
    EXPECT_TRUE(countdown.try_consume(1));
}
