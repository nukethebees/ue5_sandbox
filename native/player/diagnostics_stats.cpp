#include "player/diagnostics_stats.h"

#include <ioj/enum_strings.h>
#include <ioj/enum_traits.h>
#include <ioj/levels/team.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/entities/entity_type.h>
#include <ioj/sim/entities/team_entity_array.h>
#include <ioj/sim/levels/level_sim.h>
#include <ioj/sim/player/sim.h>
#include <ioj/sim/player/space_ship_common.h>
#include <ioj/sim/player/trigger_mode.h>
#include <ioj/sim/tasks/task_manager.h>
#include <ioj/vector.h>

#include <imgui.h>

namespace ioj {
namespace {
void draw_team_kills(sim::LevelSim const& level, sim::player::Sim const* player) {
    auto const show_value{player && player->is_alive(level.entity_tables().health)};
    if (!ImGui::BeginTable("team-kill-counts",
                           show_value ? 3 : 2,
                           ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX)) {
        return;
    }

    ImGui::TableSetupColumn("Team");
    ImGui::TableSetupColumn("Team kills");
    if (show_value) {
        ImGui::TableSetupColumn("Player kill value");
    }
    ImGui::TableHeadersRow();

    auto const& ledger{level.entity_ledger()};
    auto const& values{level.task_manager().player_kill_values()};
    for (auto const team : EnumTraits<Team>::values) {
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(to_string(team).data());
        ImGui::TableNextColumn();
        ImGui::Text("%u", ledger.count_kills(team));
        if (show_value) {
            ImGui::TableNextColumn();
            if (team == player->team) {
                ImGui::TextUnformatted("Friendly");
            } else {
                ImGui::Text("%lld", static_cast<long long>(values[team]));
            }
        }
    }
    ImGui::EndTable();
}

void draw_ship_telemetry(sim::LevelSim const& level, sim::player::Sim const& player) {
    auto const health{player.health(level.entity_tables().health)};
    auto const elapsed{static_cast<long long>(level.clock().simulation_time() * 100.0)};
    auto const& intent{player.flight_intent()};
    auto const state{player.physical_state()};
    auto const target_speed{player.target_speed()};
    ImGui::Text("Ship   Score %u   Time %lld:%02lld.%02lld",
                level.entity_ledger().kills(player.unique_entity_id),
                elapsed / 6000,
                elapsed / 100 % 60,
                elapsed % 100);
    ImGui::Text("Hull %d/%d   Energy %.0f%%   Fire %s",
                health.health.value(),
                health.max_health.value(),
                100.0 * player.energy(),
                to_string(player.laser_trigger_mode).data());
    ImGui::Text("Speed %.0f   Target %.0f cm/s", player.speed(), target_speed);
    ImGui::Text("Throttle %.2f   Action %s",
                intent.accelerator,
                to_string(player.controller_state().effective_action).data());
    ImGui::Text("Turn   Yaw %.2f   Pitch %.2f", intent.yaw, intent.pitch);

    ImGui::TextUnformatted("Velocity (X, Y, Z in cm/s)");
    auto const velocity_row{[](char const* label, Vector3d velocity) {
        ImGui::Text("%s   %.0f, %.0f, %.0f", label, velocity.x(), velocity.y(), velocity.z());
    }};
    velocity_row("Local", state.transform.inverse_transform_vector_no_scale(state.velocity));
    velocity_row("World", state.velocity);
    velocity_row("Target", state.transform.forward() * target_speed);
}

void draw_live_counts(sim::EntityCounts const& counts) {
    constexpr auto columns{static_cast<int>(enum_count<Team>()) + 2};
    constexpr auto rows{static_cast<float>(enum_count<sim::EntityType>() + 2)};
    auto const& style{ImGui::GetStyle()};
    auto const row_height{ImGui::GetTextLineHeight() + 2.f * style.CellPadding.y};
    auto const table_height{rows * row_height + style.ScrollbarSize + 2.f};
    if (!ImGui::BeginTable("live-entity-counts",
                           columns,
                           ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_ScrollX,
                           {0.f, table_height})) {
        return;
    }

    ImGui::TableSetupColumn("Live entities");
    for (auto const team : EnumTraits<Team>::values) {
        ImGui::TableSetupColumn(to_string(team).data());
    }
    ImGui::TableSetupColumn("Total");
    ImGui::TableHeadersRow();

    sim::TeamCounts team_totals{};
    sim::EntityCount total{};
    for (auto const type : EnumTraits<sim::EntityType>::values) {
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(to_string(type).data());
        sim::EntityCount type_total{};
        for (auto const team : EnumTraits<Team>::values) {
            auto const count{counts[team, type]};
            ImGui::TableNextColumn();
            ImGui::Text("%d", count);
            team_totals[team] += count;
            type_total += count;
        }
        ImGui::TableNextColumn();
        ImGui::Text("%d", type_total);
        total += type_total;
    }

    ImGui::TableNextColumn();
    ImGui::TextUnformatted("Total");
    for (auto const count : team_totals) {
        ImGui::TableNextColumn();
        ImGui::Text("%d", count);
    }
    ImGui::TableNextColumn();
    ImGui::Text("%d", total);
    ImGui::EndTable();
}
}

void draw_diagnostics_stats(sim::LevelSim const& level) {
    auto* storage{ImGui::GetStateStorage()};
    auto const size_id{ImGui::GetID("stats-text-size-percent")};
    auto size_percent{storage->GetInt(size_id, 150)};
    if (ImGui::SliderInt(
            "Text size", &size_percent, 100, 200, "%d%%", ImGuiSliderFlags_AlwaysClamp)) {
        storage->SetInt(size_id, size_percent);
    }

    auto const& style{ImGui::GetStyle()};
    ImGui::PushFont(nullptr, style.FontSizeBase * (static_cast<float>(size_percent) / 100.f));
    auto const available_width{ImGui::GetContentRegionAvail().x};
    auto const* player{level.player_ship_simulation()};
    ImGui::BeginGroup();
    draw_team_kills(level, player);
    ImGui::EndGroup();
    if (player) {
        auto const team_width{ImGui::GetItemRectSize().x};
        auto const minimum_ship_width{20.f * ImGui::GetFontSize()};
        if (team_width + style.ItemSpacing.x + minimum_ship_width <= available_width) {
            ImGui::SameLine();
        }
        ImGui::BeginGroup();
        ImGui::PushTextWrapPos(0.f);
        draw_ship_telemetry(level, *player);
        ImGui::PopTextWrapPos();
        ImGui::EndGroup();
    }

    ImGui::Spacing();
    draw_live_counts(level.entity_ledger().count_alive_per_team_and_type());
    ImGui::PopFont();
}
}
