#pragma once

#include "ioj/s7/field_constraints.h"
#include "ioj/s7/record_reader.h"
#include "ioj/sim/turrets/turret_sim_config.h"

#include <cstddef>
namespace ioj::s7 {
template <>
struct TypeReader<sim::TurretSimConfig> : RecordReader<sim::TurretSimConfig> {
    template <std::size_t I>
    static void checks(auto&& check) {
        if constexpr (I == 0U) {
            check(ioj::s7::constraints::finite);
        }
    }
};
} // namespace ioj::s7
