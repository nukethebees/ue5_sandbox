#pragma once

#include <ioj/duration.h>
#include <ioj/levels/level_definition.h>
#include <ioj/sim/levels/level_sim_init_data.h>
#include <ioj/sim/levels/level_validation.h>

#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <vector>

namespace ioj::sim {
enum class PlayerParticipation : std::uint8_t { Include, Omit };

using LevelSimulationBuildResult = std::expected<LevelSimInitData, LevelSimulationBuildErrors>;

[[nodiscard]] auto validate_level_simulation_init_data(LevelSimInitData const& data)
    -> LevelSimulationValidationResult;

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
struct LevelRunTiming {
    std::optional<PositiveFinite<double>> time_scale;
    std::optional<Duration> duration;
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

[[nodiscard]] auto make_level_simulation_init_data(
    levels::LevelDefinition const& definition,
    LevelSimInitData inputs,
    settings::Settings const& settings,
    LevelRunTiming timing,
    PlayerParticipation player_participation = PlayerParticipation::Include)
    -> LevelSimulationBuildResult;
[[nodiscard]] auto make_level_simulation_init_data(levels::LevelDefinition const& definition,
                                                   LevelSimInitData inputs,
                                                   LevelRunTiming timing)
    -> LevelSimulationBuildResult;
}
