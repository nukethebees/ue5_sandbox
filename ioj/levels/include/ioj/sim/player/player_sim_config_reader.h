#pragma once

#include "ioj/s7/field_constraints.h"
#include "ioj/s7/record_reader.h"
#include "ioj/sim/player/player_sim_config.h"

#include <cstddef>
namespace ioj::s7 {
template <>
struct TypeReader<sim::PlayerSimConfig> : RecordReader<sim::PlayerSimConfig> {
    template <std::size_t I>
    static void checks(auto&& check) {
        if constexpr (I == 14U) {
            check(ioj::s7::constraints::finite);
        }
        if constexpr (I == 15U) {
            check(ioj::s7::constraints::finite);
        }
        if constexpr (I == 16U) {
            check(ioj::s7::constraints::finite);
        }
        if constexpr (I == 17U) {
            check(ioj::s7::constraints::finite);
        }
        if constexpr (I == 18U) {
            check(ioj::s7::constraints::finite);
        }
        if constexpr (I == 19U) {
            check(ioj::s7::constraints::finite);
        }
    }
};
} // namespace ioj::s7
