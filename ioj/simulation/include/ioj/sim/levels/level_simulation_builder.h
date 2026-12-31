#pragma once

#include <ioj/constrained_numbers.h>
#include <ioj/levels/level_definition.h>
#include <ioj/sim/levels/level_sim_init_data.h>

#include <optional>

namespace ioj::sim {

void validate_level_simulation_init_data(LevelSimInitData const& data);

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
struct LevelRunTiming {
    std::optional<PositiveFinite<double>> time_scale;
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

[[nodiscard]] auto make_level_simulation_init_data(levels::LevelDefinition const& definition,
                                                   LevelSimInitData inputs,
                                                   LevelRunTiming timing) -> LevelSimInitData;
}
