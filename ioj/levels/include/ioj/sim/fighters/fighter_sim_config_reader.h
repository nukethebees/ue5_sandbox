#pragma once

#include "ioj/s7/field_constraints.h"
#include "ioj/s7/record_reader.h"
#include "ioj/sim/fighters/fighter_sim_config.h"

#include <cstddef>
namespace ioj::s7 {
template <>
struct TypeReader<sim::FighterSimConfig> : RecordReader<sim::FighterSimConfig> {
    template <std::size_t I>
    static void checks(auto&& check) {
        if constexpr (I == 3U) {
            check(ioj::s7::constraints::finite);
        }
        if constexpr (I == 4U) {
            check(ioj::s7::constraints::finite);
        }
        if constexpr (I == 18U) {
            check(ioj::s7::constraints::finite);
        }
    }
};
} // namespace ioj::s7
