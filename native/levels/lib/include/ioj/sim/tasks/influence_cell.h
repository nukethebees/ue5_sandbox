#pragma once

#include <ioj/levels/team.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace ioj::sim::tasks {
enum class InfluenceField : std::uint8_t {
    Population,
    CapitalStrength,
    FighterStrength,
    CombatStrength,
    DesiredFighterStrength,
    ProtectionDeficit,
    CommittedDefence,
    RecentCombatLosses,
};

inline constexpr std::size_t influence_field_count{
    static_cast<std::size_t>(InfluenceField::RecentCombatLosses) + 1};
inline constexpr std::size_t influence_team_slots{enum_count<Team>() + 1};

inline auto influence_field_offset(std::size_t cell_count,
                                   InfluenceField field,
                                   std::optional<Team> team) -> std::size_t {
    auto const slot{team ? static_cast<std::size_t>(*team) : enum_count<Team>()};
    return (static_cast<std::size_t>(field) * influence_team_slots + slot) * cell_count;
}

inline auto influence_field_values(std::span<float const> raw_values,
                                   std::size_t cell_count,
                                   InfluenceField field,
                                   std::optional<Team> team = {}) -> std::span<float const> {
    return raw_values.subspan(influence_field_offset(cell_count, field, team), cell_count);
}
}
