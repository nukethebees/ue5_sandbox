#include <ioj/presentation/capital_explosion_timing.h>

#include <gtest/gtest.h>

namespace ioj::presentation {
TEST(CapitalExplosionTiming, FinaleFollowsTheLastSmallBlast) {
    CapitalExplosionTiming const timing{6, 0.1f, 0.15f};
    EXPECT_FLOAT_EQ(timing.small_delay(0), 0.f);
    EXPECT_FLOAT_EQ(timing.small_delay(1), 0.1f);
    EXPECT_FLOAT_EQ(timing.small_delay(5), 0.5f);
    EXPECT_FLOAT_EQ(timing.main_delay(), 0.65f);
}

TEST(CapitalExplosionTiming, NoSmallBlastsStartsFinaleImmediately) {
    CapitalExplosionTiming const timing{0, 0.1f, 0.15f};
    EXPECT_FLOAT_EQ(timing.main_delay(), 0.f);
}
}
