#include "player/diagnostics_stats.h"

#include "player/diagnostics_number.h"
#include <ioj/column_math.h>
#include <ioj/enum_strings.h>
#include <ioj/enum_traits.h>
#include <ioj/levels/team.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/entities/entity_type.h>
#include <ioj/sim/entities/team_entity_array.h>
#include <ioj/sim/fighters/sim.h>
#include <ioj/sim/infrastructure/economy.h>
#include <ioj/sim/infrastructure/entities.h>
#include <ioj/sim/infrastructure/power_node_mode.h>
#include <ioj/sim/infrastructure/resource_building_mode.h>
#include <ioj/sim/infrastructure/resource_type.h>
#include <ioj/sim/levels/level_read_access.h>
#include <ioj/sim/levels/level_sim.h>
#include <ioj/sim/ordnance/sim.h>
#include <ioj/sim/player/sim.h>
#include <ioj/sim/player/space_ship_common.h>
#include <ioj/sim/player/trigger_mode.h>
#include <ioj/sim/repair_craft/sim.h>
#include <ioj/sim/tasks/task_manager.h>
#include <ioj/vector.h>

#include <imgui.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <format>

namespace ioj {
namespace {
template <typename T>
void draw_number(T value, std::format_string<T&> format = "{}") {
    ImGui::TextUnformatted(diagnostics_number(value, format).c_str());
}

void draw_xyz(char const* label, Vector3d value) {
    ImGui::Text("%s   %s, %s, %s",
                label,
                diagnostics_number(value.x(), "{:.0f}").c_str(),
                diagnostics_number(value.y(), "{:.0f}").c_str(),
                diagnostics_number(value.z(), "{:.0f}").c_str());
}

void draw_deposit_stock(sim::Economy const& economy, sim::EntityId id) {
    auto const stock{economy.deposit_stock(id)};
    auto const capacity{economy.settings().deposit_capacity};
    ImGui::Text("%s / %s", diagnostics_number(stock).c_str(), diagnostics_number(capacity).c_str());
}

void draw_destination_target(sim::EntityTables const& tables, sim::EntityId target) {
    if (target.is_valid() && tables.lookups.has_live_handle(target)) {
        ImGui::Text(
            "Target   %s   ID %u", to_string(target.entity_type()).data(), target.raw_value());
        draw_xyz("Target position (cm)", tables.locations.const_view(target.entity_type())[target]);
    }
}

void draw_refill_time(sim::Economy const& economy, sim::EntityId id) {
    if (economy.deposit_stock(id) >= economy.settings().deposit_capacity) {
        ImGui::TextUnformatted("Full");
    } else {
        ImGui::Text("%s s",
                    diagnostics_number(economy.deposit_refill_seconds(id), "{:.1f}").c_str());
    }
}

void draw_selected_entity(sim::LevelSim const& level, sim::EntityId id) {
    ImGui::SeparatorText("Selected entity");
    if (!id.is_valid()) {
        ImGui::TextUnformatted("Click an entity in the game window to inspect it.");
        return;
    }
    auto const type{id.entity_type()};
    ImGui::Text("%s   ID %u", to_string(type).data(), id.raw_value());
    auto const& tables{level.entity_tables()};
    if (!level.entity_ledger().is_valid_unique_id(id) || !tables.lookups.has_live_handle(id)) {
        ImGui::TextUnformatted("No longer present");
        return;
    }

    auto const handle{tables.lookups.for_type(type).entries()[id.index()]};
    ImGui::Text("Team   %s", is_unowned(type) ? "Unowned" : to_string(handle.team()).data());
    if (is_damageable(type)) {
        ImGui::Text("Health   %s", diagnostics_number(tables.health.health(id).value()).c_str());
    }
    if (!is_unowned(type)) {
        ImGui::Text("Kills   %s", diagnostics_number(level.entity_ledger().kills(id)).c_str());
    }
    auto const position{tables.locations.const_view(type)[id]};
    draw_xyz("Position (cm)", position);
    if (sim::VelocityTable::is_supported_type(type)) {
        draw_xyz("Velocity (cm/s)", tables.velocities.const_view(type)[id]);
    }

    auto const access{level.read_access()};
    auto const& economy{access.economy()};
    switch (type) {
        case sim::EntityType::CapitalShip:
            if (auto const goal{level.task_manager().capital_cohesion().goal(id)}) {
                draw_xyz("Destination (cm)", *goal);
            }
            return;
        case sim::EntityType::Fighter: {
            auto const fighters{access.fighters().entities()};
            auto const& manager{level.task_manager()};
            auto const executors{tables.executors.const_view<sim::EntityType::Fighter>()};
            auto const pending{executors.pending_tasks[id.index()]};
            auto const current{pending.is_valid() ? manager.first_instruction(pending)
                                                  : executors.current_instructions[id.index()]};
            auto instruction{manager.instruction(current)};
            if (instruction.kind() == sim::tasks::InstructionKind::MoveThroughCell) {
                auto const cell{instruction.move_through_cell().location_index()};
                draw_xyz("Waypoint (cm)", manager.influence_grid().cell_centre(cell));
                instruction =
                    manager.instruction(sim::tasks::InstructionHandle{current.index() + 1});
            } else {
                auto const destination{
                    vector_at(fighters.view_desired_move_locations().resolve(), handle.index())};
                draw_xyz("Destination (cm)", Vector3d{destination});
            }
            if (instruction.kind() == sim::tasks::InstructionKind::Kill) {
                draw_destination_target(tables, instruction.kill());
            }
            return;
        }
        case sim::EntityType::RepairCraft:
            draw_destination_target(
                tables, access.repair_craft().get_entities().target_ids()[handle.index()]);
            return;
        case sim::EntityType::Missile:
            draw_destination_target(tables, access.ordnance().guidance_target(id));
            return;
        case sim::EntityType::PowerNode: {
            auto const& node{access.infrastructure().rows(type)[handle.index()]};
            ImGui::Text("Role   %s", to_string(node.power_node_mode).data());
            ImGui::Text("Supplied   %s", diagnostics_number(economy.supplied_count(id)).c_str());
            ImGui::Text(
                "Attack value bonus   %s",
                diagnostics_number(level.task_manager().power_node_attack_bonus(id)).c_str());
            break;
        }
        case sim::EntityType::ResourceBuilding: {
            auto const& building{access.infrastructure().rows(type)[handle.index()]};
            ImGui::Text("%s   %s",
                        to_string(building.resource_building_mode).data(),
                        to_string(building.resource_type).data());
            ImGui::Text("Stored   %s", diagnostics_number(economy.stored_quantity(id)).c_str());
            break;
        }
        case sim::EntityType::PointsFactory:
        case sim::EntityType::MissilePlatform:
        case sim::EntityType::Turret:
            break;
        case sim::EntityType::ResourceDeposit: {
            auto const& deposit{access.infrastructure().rows(type)[handle.index()]};
            ImGui::Text("Resource   %s", to_string(deposit.resource_type).data());
            ImGui::Text("Collection radius   %s m",
                        diagnostics_number(economy.collection_radius() / 100., "{:.1f}").c_str());
            ImGui::TextUnformatted("Stock");
            ImGui::SameLine();
            draw_deposit_stock(economy, id);
            ImGui::TextUnformatted("Next unit");
            ImGui::SameLine();
            draw_refill_time(economy, id);
            return;
        }
        case sim::EntityType::Transport: {
            auto const source{economy.cargo_source(id)};
            if (auto const destination{economy.transport_destination(id, position)}) {
                auto const target{destination->entity};
                ImGui::Text("%s   %s   ID %u",
                            source.is_valid() ? "Delivering to" : "Collecting from",
                            to_string(target.entity_type()).data(),
                            target.raw_value());
                draw_xyz("Destination (cm)", destination->position);
            }
            if (source.is_valid()) {
                ImGui::Text("Cargo   1 %s", to_string(economy.cargo_type(id)).data());
                ImGui::Text("Delivery value   %s points",
                            diagnostics_number(economy.shipment_value(id)).c_str());
            } else {
                ImGui::TextUnformatted("Cargo   Empty");
            }
            return;
        }
        default:
            return;
    }
    ImGui::Text("Power   %s", economy.powered(id) ? "On" : "Off");
}

void draw_team_kills(sim::LevelSim const& level, sim::player::Sim const* player) {
    auto const show_value{player && player->is_alive(level.entity_tables().health)};
    if (!ImGui::BeginTable("team-kill-counts",
                           show_value ? 4 : 3,
                           ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX)) {
        return;
    }

    ImGui::TableSetupColumn("Team");
    ImGui::TableSetupColumn("Team kills");
    ImGui::TableSetupColumn("Points");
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
        draw_number(ledger.count_kills(team));
        ImGui::TableNextColumn();
        draw_number(level.points(team));
        if (show_value) {
            ImGui::TableNextColumn();
            if (team == player->team) {
                ImGui::TextUnformatted("Friendly");
            } else {
                draw_number(values[team]);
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
    ImGui::Text("Ship   Score %s   Time %lld:%02lld.%02lld",
                diagnostics_number(level.entity_ledger().kills(player.unique_entity_id)).c_str(),
                elapsed / 6000,
                elapsed / 100 % 60,
                elapsed % 100);
    ImGui::Text("Hull %s/%s   Energy %.0f%%   Fire %s",
                diagnostics_number(health.health.value()).c_str(),
                diagnostics_number(health.max_health.value()).c_str(),
                100.0 * player.energy(),
                to_string(player.laser_trigger_mode).data());
    ImGui::Text("Speed %s   Target %s cm/s",
                diagnostics_number(player.speed(), "{:.0f}").c_str(),
                diagnostics_number(target_speed, "{:.0f}").c_str());
    ImGui::Text("Throttle %.2f   Action %s",
                intent.accelerator,
                to_string(player.controller_state().effective_action).data());
    ImGui::Text("Turn   Yaw %.2f   Pitch %.2f", intent.yaw, intent.pitch);

    ImGui::TextUnformatted("Velocity (X, Y, Z in cm/s)");
    draw_xyz("Local", state.transform.inverse_transform_vector_no_scale(state.velocity));
    draw_xyz("World", state.velocity);
    draw_xyz("Target", state.transform.forward() * target_speed);
}

void draw_economy(sim::tasks::TaskManager const& tasks) {
    ImGui::SeparatorText("Economy");
    if (!ImGui::BeginTable("team-economy", 4, ImGuiTableFlags_SizingFixedFit)) {
        return;
    }

    ImGui::TableSetupColumn("Team");
    ImGui::TableSetupColumn("Est. points/min");
    ImGui::TableSetupColumn("Working routes");
    ImGui::TableSetupColumn("Guard squads");
    ImGui::TableHeadersRow();
    auto const& stats{tasks.economic_stats()};
    for (auto const team : EnumTraits<Team>::values) {
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(to_string(team).data());
        ImGui::TableNextColumn();
        draw_number(stats[team].points_per_minute, "{:.1f}");
        ImGui::TableNextColumn();
        draw_number(stats[team].working_routes);
        ImGui::TableNextColumn();
        draw_number(stats[team].guard_squads);
    }
    ImGui::EndTable();
}

void draw_resources(sim::LevelReadAccess level,
                    sim::Economy::ResourceTotals const& totals,
                    sim::Economy::ResourceTotals const& in_transit) {
    if (!ImGui::CollapsingHeader("Resources", ImGuiTreeNodeFlags_DefaultOpen)) {
        return;
    }

    auto const& economy{level.economy()};
    auto const deposits{level.infrastructure().rows(sim::EntityType::ResourceDeposit)};
    if (!deposits.empty() &&
        ImGui::BeginTable("resource-deposits", 4, ImGuiTableFlags_SizingFixedFit)) {
        ImGui::TableSetupColumn("Deposit ID");
        ImGui::TableSetupColumn("Resource");
        ImGui::TableSetupColumn("Available");
        ImGui::TableSetupColumn("Next unit");
        ImGui::TableHeadersRow();
        for (auto const& deposit : deposits) {
            ImGui::TableNextColumn();
            ImGui::Text("%u", deposit.id.raw_value());
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(to_string(deposit.resource_type).data());
            ImGui::TableNextColumn();
            draw_deposit_stock(economy, deposit.id);
            ImGui::TableNextColumn();
            draw_refill_time(economy, deposit.id);
        }
        ImGui::EndTable();
    }

    if (!ImGui::BeginTable("resource-holdings", 5)) {
        return;
    }
    ImGui::TableSetupColumn("Resource", ImGuiTableColumnFlags_WidthFixed);
    ImGui::TableSetupColumn("In transit", ImGuiTableColumnFlags_WidthFixed);
    ImGui::TableSetupColumn("Stored", ImGuiTableColumnFlags_WidthFixed);
    ImGui::TableSetupColumn("Delivered", ImGuiTableColumnFlags_WidthFixed);
    ImGui::TableSetupColumn("Stock", ImGuiTableColumnFlags_WidthStretch);
    auto const largest{std::max(std::uint64_t{1}, *std::ranges::max_element(totals))};
    auto const& counts{level.entity_ledger().count_alive_per_team_and_type()};
    auto const& delivered{economy.delivered_totals()};
    for (auto const team : EnumTraits<Team>::values) {
        if (std::ranges::none_of(EnumTraits<sim::EntityType>::values,
                                 [&](auto type) { return counts[team, type] > 0; })) {
            continue;
        }

        ImGui::TableNextRow(ImGuiTableRowFlags_Headers);
        ImGui::TableSetColumnIndex(0);
        ImGui::TextUnformatted(to_string(team).data());
        ImGui::TableHeadersRow();
        for (auto const resource : EnumTraits<sim::ResourceType>::values) {
            auto const quantity{totals[team, resource]};
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(to_string(resource).data());
            ImGui::TableNextColumn();
            draw_number(in_transit[team, resource]);
            ImGui::TableNextColumn();
            draw_number(quantity);
            ImGui::TableNextColumn();
            draw_number(delivered[team, resource]);
            ImGui::TableNextColumn();
            ImGui::ProgressBar(static_cast<float>(quantity) / static_cast<float>(largest),
                               {-1.f, ImGui::GetTextLineHeight()},
                               "");
        }
    }
    ImGui::EndTable();
}

void draw_faction_aggression(sim::tasks::TaskManager const& tasks) {
    if (!ImGui::CollapsingHeader("Faction aggression")) {
        return;
    }

    ImGui::TextUnformatted("Columns show the attacking team");
    constexpr auto columns{static_cast<int>(enum_count<Team>()) + 1};
    auto const& style{ImGui::GetStyle()};
    auto const row_height{ImGui::GetTextLineHeight() + 2.f * style.CellPadding.y};
    if (!ImGui::BeginTable("faction-aggression",
                           columns,
                           ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_ScrollX,
                           {0.f, row_height * columns + style.ScrollbarSize + 2.f})) {
        return;
    }

    ImGui::TableSetupColumn("Responding team");
    for (auto const team : EnumTraits<Team>::values) {
        ImGui::TableSetupColumn(to_string(team).data());
    }
    ImGui::TableHeadersRow();

    auto const& scores{tasks.aggression()};
    for (auto const responder : EnumTraits<Team>::values) {
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(to_string(responder).data());
        for (auto const attacker : EnumTraits<Team>::values) {
            ImGui::TableNextColumn();
            draw_number(scores[responder][attacker]);
        }
    }
    ImGui::EndTable();
}

void draw_live_counts(sim::EntityLedger const& ledger) {
    auto const& counts{ledger.count_alive_per_team_and_type()};
    constexpr auto columns{static_cast<int>(enum_count<Team>()) + 3};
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

    ImGui::TableSetupColumn("Entity type");
    for (auto const team : EnumTraits<Team>::values) {
        ImGui::TableSetupColumn(to_string(team).data());
    }
    ImGui::TableSetupColumn("Unowned");
    ImGui::TableSetupColumn("Total");
    ImGui::TableHeadersRow();

    sim::TeamCounts team_totals{};
    sim::EntityCount unowned_total{};
    sim::EntityCount total{};
    for (auto const type : EnumTraits<sim::EntityType>::values) {
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(to_string(type).data());
        sim::EntityCount type_total{};
        for (auto const team : EnumTraits<Team>::values) {
            auto const count{counts[team, type]};
            ImGui::TableNextColumn();
            draw_number(count);
            team_totals[team] += count;
            type_total += count;
        }
        auto const unowned{ledger.count_unowned(type)};
        ImGui::TableNextColumn();
        draw_number(unowned);
        type_total += unowned;
        unowned_total += unowned;
        ImGui::TableNextColumn();
        draw_number(type_total);
        total += type_total;
    }

    ImGui::TableNextColumn();
    ImGui::TextUnformatted("Total");
    for (auto const count : team_totals) {
        ImGui::TableNextColumn();
        draw_number(count);
    }
    ImGui::TableNextColumn();
    draw_number(unowned_total);
    ImGui::TableNextColumn();
    draw_number(total);
    ImGui::EndTable();
}

auto begin_stats_table(char const* id, char const* first, char const* second, char const* third)
    -> bool {
    if (!ImGui::BeginTable(id, 3, ImGuiTableFlags_SizingFixedFit)) {
        return false;
    }
    ImGui::TableSetupColumn(first);
    ImGui::TableSetupColumn(second);
    ImGui::TableSetupColumn(third);
    ImGui::TableHeadersRow();
    return true;
}

void count_row(char const* label, std::uint64_t left, std::uint64_t right) {
    ImGui::TableNextColumn();
    ImGui::TextUnformatted(label);
    ImGui::TableNextColumn();
    draw_number(left);
    ImGui::TableNextColumn();
    draw_number(right);
}

void draw_byte_count(std::uint64_t bytes) {
    constexpr char const* units[]{"B", "KiB", "MiB", "GiB", "TiB", "PiB", "EiB"};
    auto unit{0};
    auto amount{static_cast<double>(bytes)};
    while (amount >= 1024.0) {
        amount /= 1024.0;
        ++unit;
    }

    auto const formatted{unit == 0 ? diagnostics_number(bytes)
                                   : diagnostics_number(amount, "{:.2f}")};
    ImGui::Text("%s %s", formatted.c_str(), units[unit]);
}

void grid_memory_row(char const* label, std::uint64_t dynamic_bytes, std::uint64_t static_bytes) {
    ImGui::TableNextColumn();
    ImGui::TextUnformatted(label);
    ImGui::TableNextColumn();
    draw_byte_count(dynamic_bytes);
    ImGui::TableNextColumn();
    draw_byte_count(static_bytes);
    ImGui::TableNextColumn();
    draw_byte_count(dynamic_bytes + static_bytes);
}

void draw_memory_stats(DiagnosticsStats const& stats) {
    ImGui::SeparatorText("Simulation memory");
    if (begin_stats_table("game-allocator", "Game allocator", "Live", "Peak")) {
        count_row("Bytes", stats.game.live_bytes, stats.game.peak_live_bytes);
        count_row(
            "Allocations", stats.game.live_allocation_count, stats.game.peak_live_allocation_count);
        ImGui::EndTable();
    }
    ImGui::Text("Level arena   %s / %s bytes",
                diagnostics_number(stats.level_used).c_str(),
                diagnostics_number(stats.level_capacity).c_str());
    if (begin_stats_table("scratch-allocators", "Scratch", "Tick", "Phase")) {
        count_row("Capacity (bytes)", stats.tick.capacity_bytes, stats.phase.capacity_bytes);
        count_row("Last tick peak (bytes)",
                  stats.tick.last_frame_claimed_bytes,
                  stats.phase.last_frame_claimed_bytes);
        count_row("Last tick payload (bytes)",
                  stats.tick.last_frame_payload_bytes,
                  stats.phase.last_frame_payload_bytes);
        count_row("Last tick padding (bytes)",
                  stats.tick.last_frame_padding_bytes,
                  stats.phase.last_frame_padding_bytes);
        count_row("Last tick root claims",
                  stats.tick.last_frame_root_claim_count,
                  stats.phase.last_frame_root_claim_count);
        count_row("Lifetime overflows", stats.tick.overflow_count, stats.phase.overflow_count);
        ImGui::EndTable();
    }
}

void draw_grid_stats(DiagnosticsStats const& stats, bool query_timing) {
    auto const& grid{stats.interval};
    ImGui::Text("Logical cells   %s", diagnostics_number(grid.logical_cells).c_str());
    ImGui::Text("Directory entries per grid   %s",
                diagnostics_number(grid.directory_entries).c_str());
    ImGui::Text("Cells per chunk side   %s", diagnostics_number(grid.chunk_side).c_str());
    ImGui::Text("Static builds since load   %s (%s ms)",
                diagnostics_number(stats.previous.static_build_count).c_str(),
                diagnostics_number(stats.previous.static_build_nanoseconds / 1'000'000.0, "{:.3f}")
                    .c_str());
    if (begin_stats_table("collision-grid", "Storage", "Dynamic", "Static")) {
        count_row("Active chunks", grid.dynamic_active_chunks, grid.static_active_chunks);
        count_row(
            "Peak active chunks", grid.dynamic_allocated_chunks, grid.static_allocated_chunks);
        count_row("Occupied cells", grid.dynamic_occupied_cells, grid.static_occupied_cells);
        count_row("Memberships", grid.dynamic_memberships, grid.static_memberships);
        ImGui::EndTable();
    }

    if (ImGui::BeginTable("grid-memory", 4, ImGuiTableFlags_SizingFixedFit)) {
        ImGui::TableSetupColumn("Memory");
        ImGui::TableSetupColumn("Dynamic");
        ImGui::TableSetupColumn("Static");
        ImGui::TableSetupColumn("Total");
        ImGui::TableHeadersRow();
        grid_memory_row("Chunk pool", grid.dynamic_chunk_bytes, grid.static_chunk_bytes);
        grid_memory_row("Directory", grid.dynamic_directory_bytes, grid.static_directory_bytes);
        grid_memory_row("Memberships", grid.dynamic_membership_bytes, grid.static_membership_bytes);
        ImGui::EndTable();
    }

    ImGui::Text("Activity over %s s", diagnostics_number(stats.interval_seconds, "{:.2f}").c_str());
    if (begin_stats_table("grid-activity", "Operation", "Count", "Total ms")) {
        auto const activity_row{
            [](char const* label, std::uint64_t count, std::uint64_t nanoseconds) {
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(label);
                ImGui::TableNextColumn();
                draw_number(count);
                ImGui::TableNextColumn();
                draw_number(nanoseconds / 1'000'000.0, "{:.3f}");
            }};
        activity_row("Dynamic rebuild", grid.rebuild_count, grid.rebuild_nanoseconds);
        activity_row("Static build", grid.static_build_count, grid.static_build_nanoseconds);
        if (query_timing) {
            activity_row("Line traces", grid.line_queries, grid.line_nanoseconds);
            activity_row("Sweeps", grid.sweep_queries, grid.sweep_nanoseconds);
            activity_row("Range queries", grid.range_queries, grid.range_nanoseconds);
            activity_row("Overlap passes", grid.overlap_queries, grid.overlap_nanoseconds);
        }
        ImGui::EndTable();
    }
}
}

void DiagnosticsStats::suspend(sim::LevelSim const& level) {
    if (sampled_at != Clock::time_point{}) {
        level.spatial_query_manager().set_grid_instrumentation(false);
        sampled_at = {};
    }
}

void DiagnosticsStats::draw(sim::LevelSim const& level,
                            Clock::time_point now,
                            sim::EntityId selected_entity) {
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
    if (!player || selected_entity.is_valid()) {
        draw_selected_entity(level, selected_entity);
    }

    ImGui::SeparatorText("Team scores");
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

    auto const sample_due{sampled_at == Clock::time_point{} ||
                          now - sampled_at >= std::chrono::seconds{1}};
    auto const access{level.read_access()};
    if (sample_due) {
        resource_totals = access.economy().resource_totals(access.infrastructure());
        in_transit = access.economy().transit_totals(access.infrastructure());
    }

    ImGui::SeparatorText("Live entities");
    draw_live_counts(level.entity_ledger());
    draw_economy(level.task_manager());
    draw_resources(access, resource_totals, in_transit);
    draw_faction_aggression(level.task_manager());

    auto const timing_id{ImGui::GetID("grid-query-timing")};
    bool query_timing{storage->GetBool(timing_id)};
    auto const& grid{level.spatial_query_manager()};
    ImGui::SeparatorText("Collision grid");
    if (ImGui::Checkbox("Measure spatial queries", &query_timing)) {
        storage->SetBool(timing_id, query_timing);
        sampled_at = {};
    }

    auto const first_sample{sampled_at == Clock::time_point{}};
    if (first_sample || sample_due) {
        if (first_sample) {
            grid.set_grid_instrumentation(query_timing);
        }
        auto const current{grid.grid_statistics()};
        interval = current.activity_since(first_sample ? current : previous);
        previous = current;
        interval_seconds =
            first_sample ? 0.0 : std::chrono::duration<double>{now - sampled_at}.count();
        sampled_at = now;
        auto const& memory{level.memory_manager()};
        game = memory.game_memory().stats();
        level_used = memory.level_memory().used_bytes();
        level_capacity = memory.level_memory().capacity_bytes();
        tick = memory.tick_memory().stats();
        phase = memory.phase_memory().stats();
    }

    draw_grid_stats(*this, query_timing);
    draw_memory_stats(*this);
    ImGui::PopFont();
}
}
