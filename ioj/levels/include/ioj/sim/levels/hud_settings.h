#pragma once

#include "ioj/s7/record_schema.h"
#include "ioj/sim/levels/hud_update_period.h"

#include <array>
#include <string_view>
namespace ioj::sim {
struct HudSettings {
    static constexpr std::array<std::string_view, 2> member_names{"player_status_update_period",
                                                                  "entity_count_update_period"};
    bool operator==(HudSettings const&) const = default;
    HudUpdatePeriod player_status_update_period{0.25f};
    HudUpdatePeriod entity_count_update_period{0.25f};
};
} // namespace ioj::sim
namespace ioj::s7 {
template <>
struct RecordSchema<sim::HudSettings> {
    static constexpr std::string_view tag{"hud"};
    static constexpr std::array<std::string_view, 2> field_names{"player-status-update-period",
                                                                 "entity-count-update-period"};
};
} // namespace ioj::s7
