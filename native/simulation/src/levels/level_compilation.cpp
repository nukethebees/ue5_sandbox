#include <ioj/sim/levels/level_compilation.h>

#include <ioj/column_math.h>
#include <ioj/diagnostics.h>
#include <ioj/expected.h>
#include <ioj/rotator_math.h>
#include <ioj/sim/entities/unowned_entity_team.h>
#include <ioj/sim/expressions/expr_compilation_context.h>
#include <ioj/sim/infrastructure/entities.h>
#include <ioj/sim/levels/level_event_manager.h>
#include <ioj/sim/sim_time.h>
#include <ioj/sim/turrets/turret_weapon.h>
#include <ioj/team_array.h>
#include <ioj/transform3d.h>

#include <algorithm>
#include <array>
#include <limits>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace ioj::levels {
namespace {
struct EventSource {
    sim::TimerTicks execution_tick{};
    std::uint32_t source_index{};
};

auto infrastructure_type(EntityArchetype const archetype) -> sim::EntityType {
    switch (archetype) {
        case EntityArchetype::Mine:
            return sim::EntityType::Mine;
        case EntityArchetype::Asteroid:
            return sim::EntityType::Asteroid;
        case EntityArchetype::PowerNode:
            return sim::EntityType::PowerNode;
        case EntityArchetype::PointsFactory:
            return sim::EntityType::PointsFactory;
        case EntityArchetype::ResourceBuilding:
            return sim::EntityType::ResourceBuilding;
        case EntityArchetype::Transport:
            return sim::EntityType::Transport;
        case EntityArchetype::MissilePlatform:
            return sim::EntityType::MissilePlatform;
        default:
            fatal_error("Unsupported infrastructure archetype");
    }
}

auto entity_index(LevelDefinition const& definition, EntityId const& id) -> sim::LevelEntityRef {
    auto const& entity{definition.entity(id)};
    return sim::LevelEntityRef{static_cast<std::uint32_t>(&entity - definition.entities().data())};
}

} // namespace

auto compile_timer_duration(Duration const duration, Frequency const tick_rate)
    -> LevelCompilationResult<sim::TimerTicks> {
    auto const ticks{sim::try_duration_to_tick_period<sim::TimerTicks>(tick_rate, duration)};
    if (!ticks) {
        return ioj::err<LevelCompilationResult<sim::TimerTicks>>(
            1, "Timer duration exceeds tick range");
    }
    return ticks->get();
}

auto compile_level(LevelDefinition const& level, sim::LevelSimInitData& output)
    -> LevelCompilationResult<void> {
    using Result = LevelCompilationResult<void>;

    auto const& definition{level};

    auto const tick_rate{output.clock_settings.tick_rate};
    auto const& capital_config{output.capital_ships};
    auto const& turret_config{output.turrets};
    auto& definitions{output.level_events};
    output.level_metadata = definition.metadata();
    output.relationships = definition.relationships();
    if (!definition.player_entity_id().empty()) {
        output.player_entity_ref = entity_index(definition, definition.player_entity_id());
    }

    auto const& logic{definition.logic()};
    std::unordered_set<EntityId> grouped;
    for (auto const& group : logic.spawn_groups) {
        grouped.insert(group.entities.begin(), group.entities.end());
    }

    auto const level_entities{definition.entities()};
    std::vector<EventSource> sources;
    auto const entity_count{static_cast<std::uint32_t>(level_entities.size())};
    sources.reserve(static_cast<std::size_t>(entity_count));
    for (std::uint32_t index{}; index < entity_count; ++index) {
        auto const& entity{level_entities[static_cast<std::size_t>(index)]};
        if (entity.archetype != EntityArchetype::PlayerFighter && !grouped.contains(entity.id)) {
            auto tick{compile_timer_duration(Duration::make(entity.spawn_time_seconds), tick_rate)};
            if (!tick) {
                return ioj::err<Result>(std::move(tick.error()));
            }
            sources.push_back({*tick, index});
        }
    }
    std::ranges::sort(sources, [](EventSource const& left, EventSource const& right) {
        return left.execution_tick < right.execution_tick ||
               (left.execution_tick == right.execution_tick &&
                left.source_index < right.source_index);
    });

    auto& fighter_spawns{definitions.fighter_spawns()};
    std::int32_t capital_count{};
    std::int32_t turret_count{};
    std::int32_t spinner_count{};
    std::int32_t repair_craft_count{};
    TeamArray<bool> participating_teams{};
    for (auto const& entity : level_entities) {
        if (entity.team && (entity.archetype != EntityArchetype::PlayerFighter || output.player)) {
            participating_teams[*entity.team] = true;
        }
        capital_count += entity.archetype == EntityArchetype::CapitalShip ? 1 : 0;
        turret_count += entity.archetype == EntityArchetype::StaticTurret ? 1 : 0;
        spinner_count += entity.archetype == EntityArchetype::TubeSpinner ? 1 : 0;
        repair_craft_count += entity.archetype == EntityArchetype::RepairCraft ? 1 : 0;
    }
    output.participating_team_count =
        static_cast<TeamCount>(std::ranges::count(participating_teams, true));

    definitions.capital_spawns().add_uninitialised(capital_count);
    definitions.turret_spawns().add_uninitialised(turret_count);
    definitions.spinner_spawns().add_uninitialised(spinner_count);
    definitions.repair_craft_spawns().add_uninitialised(repair_craft_count);
    auto const capital_events{definitions.capital_spawns().view()};
    auto const turret_events{definitions.turret_spawns().view()};
    auto const spinner_events{definitions.spinner_spawns().view()};
    auto const repair_craft_events{definitions.repair_craft_spawns().view()};
    std::int32_t capital_end{};
    std::int32_t turret_end{};
    std::int32_t spinner_end{};
    std::int32_t repair_craft_end{};

    auto const append_entity = [&, capital_events, turret_events](
                                   sim::LevelEntityRef const entity_index_value) {
        auto const& entity{level_entities[entity_index_value.index()]};
        if (entity.archetype == EntityArchetype::Fighter) {
            fighter_spawns.add(entity_index_value,
                               Vector3f{entity.position},
                               forward_direction(Rotator3f{entity.rotation}),
                               *entity.team);
        } else if (entity.archetype == EntityArchetype::RepairCraft) {
            auto const row{repair_craft_end++};
            repair_craft_events.entity_indices()[row] = entity_index_value;
            set_vector(repair_craft_events.view_locations(), row, Vector3f{entity.position});
            set_rotation(repair_craft_events.view_rotations(), row, Rotator3f{entity.rotation});
            repair_craft_events.teams()[row] = *entity.team;
            repair_craft_events.healths()[row] =
                entity.health.value_or(output.repair_craft.health).get();
        } else if (entity.archetype == EntityArchetype::CapitalShip) {
            auto const row{capital_end++};
            capital_events.entity_indices()[row] = entity_index_value;
            set_vector(capital_events.view_locations(), row, Vector3f{entity.position});
            set_rotation(capital_events.view_rotations(), row, Rotator3f{entity.rotation});
            capital_events.teams()[row] = *entity.team;
            capital_events.healths()[row] = entity.health.value_or(capital_config.max_health).get();
            capital_events.initial_fighter_spawn_delays()[row] =
                entity.initial_spawn_delay.value_or(NonNegativeFinite<float>{});
            capital_events.fighter_spawn_cooldowns()[row] = entity.spawn_cooldown.value_or(
                NonNegativeFinite<float>::make(capital_config.spawn_delay));
        } else if (entity.archetype == EntityArchetype::StaticTurret) {
            auto const row{turret_end++};
            turret_events.entity_indices()[row] = entity_index_value;
            set_vector(turret_events.view_locations(), row, Vector3f{entity.position});
            set_rotation(turret_events.view_rotations(), row, Rotator3f{entity.rotation});
            turret_events.teams()[row] = *entity.team;
            turret_events.healths()[row] = entity.health.value_or(turret_config.max_health).get();
            turret_events.laser_damages()[row] = entity.laser_damage.value_or(
                NonNegative<std::int32_t>::make(turret_config.laser.damage));
            turret_events.weapons()[row] = entity.weapon.value_or(sim::TurretWeapon::Projectile);
            auto beam{turret_config.beam};
            if (entity.beam) {
                beam.damage_per_second =
                    entity.beam->damage_per_second.value_or(beam.damage_per_second);
                beam.max_distance = entity.beam->max_distance.value_or(beam.max_distance);
            }
            turret_events.beam_damage_per_second()[row] = beam.damage_per_second.get();
            turret_events.beam_max_distances()[row] = beam.max_distance.get();
            turret_events.beam_radii()[row] = entity.beam_radius ? entity.beam_radius->get() : 0.f;
        } else if (entity.archetype == EntityArchetype::TubeSpinner) {
            auto const row{spinner_end++};
            spinner_events.entity_indices()[row] = entity_index_value;
            set_vector(spinner_events.view_locations(), row, Vector3f{entity.position});
            spinner_events.yaws()[row] = static_cast<float>(entity.rotation.yaw);
            spinner_events.initial_fire_point_indices()[row] =
                entity.initial_fire_point.value_or(NonNegative<std::int32_t>{});
        } else {
            auto const type{infrastructure_type(entity.archetype)};
            auto const health{!sim::is_unowned(type) && entity.health
                                  ? entity.health->get()
                                  : sim::InfrastructureEntities::default_health(type)};
            auto const supply_range{
                entity.supply_range ? entity.supply_range->get()
                                    : output.economy.default_supply_range(entity.power_node_mode)};
            definitions.add_infrastructure_spawn(
                type,
                {.reference = entity_index_value,
                 .entity = {.id = {},
                            .team = entity.team.value_or(sim::unowned_entity_team),
                            .rotation = Rotator3f{entity.rotation},
                            .power_node_mode = entity.power_node_mode,
                            .resource_building_mode = entity.resource_building_mode,
                            .resource_type = entity.resource_type,
                            .connection_range = entity.connection_range
                                                  ? entity.connection_range->get()
                                                  : output.economy.connection_range,
                            .supply_range = supply_range},
                 .position = entity.position,
                 .health = health});
        }
    };

    auto const source_count{sources.size()};
    std::size_t first{};
    while (first < source_count) {
        auto const tick{sources[first].execution_tick};
        auto const fighter_offset{static_cast<std::int32_t>(fighter_spawns.num())};
        auto const capital_offset{capital_end};
        auto const turret_offset{turret_end};
        auto const spinner_offset{spinner_end};
        auto const repair_craft_offset{repair_craft_end};
        auto const group_offset{definitions.spawn_groups().num()};
        auto end{first};
        while (end < source_count && sources[end].execution_tick == tick) {
            append_entity(sim::LevelEntityRef{sources[end].source_index});
            ++end;
        }

        definitions.add_spawn_group(sim::EntityType::Fighter,
                                    fighter_offset,
                                    static_cast<std::int32_t>(fighter_spawns.num()) -
                                        fighter_offset);
        definitions.add_spawn_group(
            sim::EntityType::CapitalShip, capital_offset, capital_end - capital_offset);
        definitions.add_spawn_group(
            sim::EntityType::Turret, turret_offset, turret_end - turret_offset);
        definitions.add_spawn_group(
            sim::EntityType::TubeSpinner, spinner_offset, spinner_end - spinner_offset);
        definitions.add_spawn_group(sim::EntityType::RepairCraft,
                                    repair_craft_offset,
                                    repair_craft_end - repair_craft_offset);
        auto const spawn{definitions.add_spawn_event(
            {group_offset, definitions.spawn_groups().num() - group_offset})};
        if (tick == 0) {
            definitions.enqueue(spawn);
        } else {
            auto const timer{output.timers.add()};
            auto const elapsed{output.conditions.add_timer_elapsed(timer)};
            definitions.enqueue(definitions.add_start_timer_event({timer, tick}));
            definitions.add_trigger(elapsed, std::array{spawn});
        }
        first = end;
    }
    std::vector<sim::EventHandle> spawn_effects;
    for (auto const& group : logic.spawn_groups) {
        auto const fighter_offset{static_cast<std::int32_t>(fighter_spawns.num())};
        auto const capital_offset{capital_end};
        auto const turret_offset{turret_end};
        auto const spinner_offset{spinner_end};
        auto const repair_craft_offset{repair_craft_end};
        auto const first_group{definitions.spawn_groups().num()};
        for (auto const& id : group.entities) {
            append_entity(entity_index(definition, id));
        }
        definitions.add_spawn_group(sim::EntityType::Fighter,
                                    fighter_offset,
                                    static_cast<std::int32_t>(fighter_spawns.num()) -
                                        fighter_offset);
        definitions.add_spawn_group(
            sim::EntityType::CapitalShip, capital_offset, capital_end - capital_offset);
        definitions.add_spawn_group(
            sim::EntityType::Turret, turret_offset, turret_end - turret_offset);
        definitions.add_spawn_group(
            sim::EntityType::TubeSpinner, spinner_offset, spinner_end - spinner_offset);
        definitions.add_spawn_group(sim::EntityType::RepairCraft,
                                    repair_craft_offset,
                                    repair_craft_end - repair_craft_offset);
        spawn_effects.push_back(definitions.add_spawn_event(
            {first_group, definitions.spawn_groups().num() - first_group}));
    }
    auto const timers{output.timers.add(logic.timer_count, *std::pmr::get_default_resource())};
    std::unordered_map<EntityId, sim::LevelEntityRef> entities;
    for (std::uint32_t i{}; i < entity_count; ++i) {
        entities.emplace(level_entities[i].id, sim::LevelEntityRef{i});
    }
    std::vector<sim::ExprHandle> expressions(logic.expressions.size());
    output.conditions.append(logic.payloads, logic.expressions, {entities, timers}, expressions);

    for (auto const& latch : logic.latches) {
        output.conditions.add_latch({expressions[latch.when], expressions[latch.value]});
    }
    auto compile_effects{[&](std::span<EffectRef const> effects)
                             -> LevelCompilationResult<std::vector<sim::EventHandle>> {
        std::vector<sim::EventHandle> result;
        for (auto const effect : effects) {
            auto const row{effect.index()};
            switch (effect.kind()) {
                case EffectKind::Win:
                    result.push_back(definitions.add_win_event(logic.payloads.wins[row].team));
                    break;
                case EffectKind::ChangePoints:
                    result.push_back(
                        definitions.add_change_points_event(logic.payloads.points_changes[row]));
                    break;
                case EffectKind::Stop:
                    result.push_back(definitions.add_stop_event(sim::RunEndReason::LevelCompleted));
                    break;
                case EffectKind::Spawn:
                    result.push_back(spawn_effects[logic.payloads.spawns[row].group]);
                    break;
                case EffectKind::StartTimer: {
                    auto const& start{logic.payloads.timer_starts[row]};
                    auto duration{compile_timer_duration(Duration::make(start.seconds), tick_rate)};
                    if (!duration) {
                        return ioj::err<LevelCompilationResult<std::vector<sim::EventHandle>>>(
                            std::move(duration.error()));
                    }
                    result.push_back(
                        definitions.add_start_timer_event({timers[start.timer], *duration}));
                    break;
                }
            }
        }
        return result;
    }};
    auto initial{compile_effects(logic.initial_effects)};
    if (!initial) {
        return ioj::err<Result>(std::move(initial.error()));
    }
    for (auto const event : *initial) {
        definitions.enqueue(event);
    }
    for (auto const& rule : logic.rules) {
        auto effects{compile_effects(rule.effects)};
        if (!effects) {
            return ioj::err<Result>(std::move(effects.error()));
        }
        definitions.add_trigger(expressions[rule.when], *effects);
    }
    return {};
}
} // namespace levels
