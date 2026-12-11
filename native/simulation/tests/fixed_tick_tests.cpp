#include "ioj/fixed_tick.h"
#include "ioj/fixed_tick_loop.h"
#include "ioj/sim/sim_time.h"
#include "support/simulation_clock.h"
#include <ioj/sim/levels/simulation_settings.h>
#include <ioj/sim/sim_clock.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <limits>

namespace ioj::sim::tests {

TEST(FixedTick, InitialisesDerivedPeriodAndResetsAccumulator) {
    FixedTickLoop loop{.tick_rate = Frequency::make(10.0),
                       .time_scale = PositiveFinite<double>::make(2.0),
                       .accumulator = 1.0};

    loop.initialise();

    EXPECT_DOUBLE_EQ(loop.get_tick_period(), 0.1);
    EXPECT_DOUBLE_EQ(loop.accumulator, 0.0);
}

TEST(FixedTick, AccumulatesAndConsumesScaledTime) {
    FixedTickLoop loop{.tick_rate = Frequency::make(10.0),
                       .time_scale = PositiveFinite<double>::make(2.0)};
    loop.initialise();

    loop.add_time(0.03);
    EXPECT_FALSE(loop.try_tick());
    loop.add_time(0.03);
    EXPECT_TRUE(loop.try_tick());
    EXPECT_NEAR(loop.accumulator, 0.02, 1e-12);
}

TEST(FixedTick, MakesExactlyOneTickAvailable) {
    FixedTickLoop loop{.tick_rate = Frequency::make(10.0),
                       .time_scale = PositiveFinite<double>::make(2.0)};
    loop.initialise();

    loop.add_time(0.05);
    EXPECT_TRUE(loop.try_tick());
    EXPECT_FALSE(loop.try_tick());
    EXPECT_DOUBLE_EQ(loop.accumulator, 0.0);
}

TEST(FixedTick, ConsumesMultipleAccumulatedTicks) {
    FixedTickLoop loop{.tick_rate = Frequency::make(10.0)};
    loop.initialise();

    loop.add_time(0.35);
    EXPECT_TRUE(loop.try_tick());
    EXPECT_TRUE(loop.try_tick());
    EXPECT_TRUE(loop.try_tick());
    EXPECT_FALSE(loop.try_tick());
    EXPECT_NEAR(loop.accumulator, 0.05, 1e-12);
}

TEST(SimulationClock, ConvertsDurationsAndFrequencies) {
    EXPECT_EQ(frequency_to_tick_period(Frequency::make(60.0), Frequency::make(7.0)).get(), 9);
    EXPECT_EQ(duration_to_tick_period(Frequency::make(60.0), Duration::make(0.11)).get(), 7);
    auto const timer_max{std::numeric_limits<std::int32_t>::max()};
    auto const rate{Frequency::make(2.)};
    auto const last_tick{
        try_duration_to_tick_period<std::int32_t>(rate, Duration::make(timer_max / 2.))};
    ASSERT_TRUE(last_tick);
    EXPECT_EQ(last_tick->get(), timer_max);
    EXPECT_FALSE(
        try_duration_to_tick_period<std::int32_t>(rate, Duration::make((timer_max + 0.5) / 2.)));
    EXPECT_DOUBLE_EQ(simulation_time(SimTick{12}, 0.25), 3.0);
}

TEST(SimulationClock, ResetKeepsTimingAndClearsProgress) {
    SimClock clock{
        {.tick_rate = Frequency::make(10.0), .time_scale = PositiveFinite<double>::make(2.0)}};
    clock.add_time(0.075);
    ASSERT_TRUE(clock.try_tick());
    advance_to(clock, SimulationPhase::ResolutionCommit);
    clock.complete_tick();
    EXPECT_EQ(clock.get_completed_ticks(), SimTick{1});
    EXPECT_NEAR(clock.interpolation_alpha(), 0.5, 1.e-12);

    clock.reset();
    EXPECT_EQ(clock.phase(), SimulationPhase::BetweenTicks);
    EXPECT_EQ(clock.get_completed_ticks(), SimTick{});
    EXPECT_DOUBLE_EQ(clock.interpolation_alpha(), 0.0);
    EXPECT_DOUBLE_EQ(clock.tick_period(), 0.1);
    clock.add_time(0.05);
    EXPECT_TRUE(clock.try_tick());
}

TEST(SimulationSettings, AcceptsFrequenciesAboveTickRate) {
    settings::Settings fast;
    for (auto const member : {&FighterSimConfig::avoidance_clear_update_frequency,
                              &FighterSimConfig::avoidance_update_frequency,
                              &FighterSimConfig::avoidance_active_update_frequency,
                              &FighterSimConfig::avoidance_immediate_update_frequency}) {
        fast.fighters.*member = PositiveFinite<float>{std::numeric_limits<float>::max()};
    }
    fast.turrets.target_refresh_frequency =
        ::ioj::PositiveFinite<float>::make(std::numeric_limits<float>::max());
    EXPECT_TRUE(validate_settings(fast));
}

TEST(SimulationSettings, ChecksCountdownFrequencyBoundsBeforeNarrowing) {
    auto check_boundary = [](auto assign, double const maximum, std::string_view const path) {
        settings::Settings settings;
        settings.tick.tick_rate = Frequency::make(maximum);
        assign(settings, 1.f);
        EXPECT_TRUE(validate_settings(settings));

        settings.tick.tick_rate = Frequency::make(settings.tick.tick_rate.hz() + 0.25);
        auto const result{validate_settings(settings)};
        ASSERT_FALSE(result);
        EXPECT_TRUE(std::ranges::any_of(
            result.error(), [&](auto const& error) { return error.node_path == path; }));
    };
    check_boundary(
        [](auto& s, float value) {
            s.fighters.avoidance_clear_update_frequency = ::ioj::PositiveFinite<float>::make(value);
        },
        std::numeric_limits<std::int16_t>::max(),
        "fighters.avoidance-clear-update-frequency");
    check_boundary(
        [](auto& s, float value) {
            s.turrets.target_refresh_frequency = ::ioj::PositiveFinite<float>::make(value);
        },
        std::numeric_limits<std::int16_t>::max(),
        "turrets.target-refresh-frequency");
    check_boundary(
        [](auto& s, float hz) {
            s.fighters.laser.rounds_per_minute = PositiveFinite<float>::make(60.f * hz);
        },
        std::numeric_limits<std::int16_t>::max(),
        "fighters.laser.rounds-per-minute");
}

TEST(SimulationSettings, ChecksCountdownDurationBoundsBeforeNarrowing) {
    settings::Settings settings;
    settings.tick.tick_rate = Frequency::make(1.0);
    settings.fighters.attack_retry_cooldown =
        NonNegativeFinite<float>{static_cast<float>(std::numeric_limits<std::int16_t>::max())};
    EXPECT_TRUE(validate_settings(settings));
    settings.fighters.attack_retry_cooldown = NonNegativeFinite<float>{32767.5f};
    EXPECT_FALSE(validate_settings(settings));
    settings.fighters.attack_retry_cooldown = NonNegativeFinite<float>{0.f};
    EXPECT_TRUE(validate_settings(settings));

    settings.fighters.laser.rounds_per_minute = PositiveFinite<float>{60.f / 32766.f};
    EXPECT_TRUE(validate_settings(settings));
    settings.fighters.laser.rounds_per_minute = PositiveFinite<float>{60.f / 32768.f};
    EXPECT_FALSE(validate_settings(settings));
}

} // namespace tests
