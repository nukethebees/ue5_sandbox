#include "ioj/sim/deterministic_bias.h"

#include <gtest/gtest.h>

#include <array>
#include <limits>

namespace ioj::sim::tests {

TEST(DeterministicBias, StableGeneration) {
    constexpr auto biases{make_deterministic_biases(42, 7)};

    EXPECT_EQ(biases.integral, 2'408'474'220u);
    EXPECT_FLOAT_EQ(biases.floating, 0.85223466f);
}

TEST(DeterministicBias, ValidFloatRange) {
    struct BiasInputs {
        std::int32_t first_input;
        std::int32_t second_input;
    };
    constexpr std::array cases{
        BiasInputs{0, 0},
        BiasInputs{1, 0},
        BiasInputs{0, 1},
        BiasInputs{-1, -1},
        BiasInputs{std::numeric_limits<std::int32_t>::min(),
                   std::numeric_limits<std::int32_t>::max()},
        BiasInputs{std::numeric_limits<std::int32_t>::max(),
                   std::numeric_limits<std::int32_t>::min()},
    };

    for (auto const [first, second] : cases) {
        auto const biases{make_deterministic_biases(first, second)};
        EXPECT_GE(biases.floating, 0.f);
        EXPECT_LT(biases.floating, 1.f);
    }
}

TEST(DeterministicBias, BothInputsAffectResults) {
    constexpr auto base{make_deterministic_biases(42, 7)};
    constexpr auto changed_first{make_deterministic_biases(43, 7)};
    constexpr auto changed_second{make_deterministic_biases(42, 8)};

    EXPECT_NE(changed_first.integral, base.integral);
    EXPECT_NE(changed_first.floating, base.floating);
    EXPECT_NE(changed_second.integral, base.integral);
    EXPECT_NE(changed_second.floating, base.floating);
}

TEST(DeterministicBias, GeneratesIntegralBiasesFromEntityIds) {
    std::array const ids{EntityId(42, EntityType::Fighter), EntityId(43, EntityType::Fighter)};
    std::array<std::uint32_t, 2> integral_out{};

    ASSERT_TRUE(make_deterministic_biases(ids, integral_out));
    EXPECT_EQ(integral_out[0],
              make_deterministic_integral_bias(static_cast<std::int32_t>(ids[0].raw_value()), 0));
    EXPECT_EQ(integral_out[1],
              make_deterministic_integral_bias(static_cast<std::int32_t>(ids[1].raw_value()), 0));
}

} // namespace tests
