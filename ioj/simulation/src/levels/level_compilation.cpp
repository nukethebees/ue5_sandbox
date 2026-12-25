#include <ioj/sim/levels/level_compilation.h>

#include <ioj/column_math.h>
#include <ioj/expected.h>
#include <ioj/rotator_math.h>
#include <ioj/sim/expressions/expr_compilation_context.h>
#include <ioj/sim/levels/level_event_manager.h>
#include <ioj/sim/time/sim_time.h>
#include <ioj/transform3f.h>

#include <algorithm>
#include <array>
#include <limits>
#include <memory_resource>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace ioj::levels {
namespace {
struct EventSource {
    sim::TimerTicks execution_tick{};
    std::uint32_t source_index{};
};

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
    output.participating_team_count = static_cast<TeamCount>(participating_team_count(definition));
    if (!definition.player_entity_id().empty()) {
        output.player_entity_ref = entity_index(definition, definition.player_entity_id());
    }

    std::pmr::monotonic_buffer_resource scratch{definitions.memory_resource()};
    auto const& logic{definition.logic()};
    std::pmr::unordered_set<EntityId> grouped{&scratch};
    for (auto const& group : logic.spawn_groups) {
        grouped.insert(group.entities.begin(), group.entities.end());
    }

    auto const level_entities{definition.entities()};
    std::pmr::vector<EventSource> sources{&scratch};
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

    std::uint32_t fighter_count{};
    std::uint32_t capital_count{};
    std::uint32_t turret_count{};
    for (auto const& entity : level_entities) {
        fighter_count += entity.archetype == EntityArchetype::Fighter ? 1 : 0;
        capital_count += entity.archetype == EntityArchetype::CapitalShip ? 1 : 0;
        turret_count += entity.archetype == EntityArchetype::StaticTurret ? 1 : 0;
    }

    auto const group_limit{fighter_count + capital_count + turret_count};
    definitions.spawn_groups() = sim::LevelSpawnGroups{group_limit, 0};
    definitions.spawn_groups().reserve(group_limit);
    auto& fighter_spawns{definitions.fighter_spawns()};
    fighter_spawns = sim::FighterSpawnQueue{fighter_count, 0};
    fighter_spawns.reserve(fighter_count);
    auto& capital_spawns{definitions.capital_spawns()};
    capital_spawns = sim::LevelCapitalSpawnEvents{capital_count, 0};
    capital_spawns.reserve(capital_count);
    auto const capital_events{capital_spawns.unchecked_add_uninitialised(capital_count)};
    auto& turret_spawns{definitions.turret_spawns()};
    turret_spawns = sim::LevelTurretSpawnEvents{turret_count, 0};
    turret_spawns.reserve(turret_count);
    auto const turret_events{turret_spawns.unchecked_add_uninitialised(turret_count)};

    std::int32_t capital_end{};
    std::int32_t turret_end{};

    auto const append_entity = [&, capital_events, turret_events](
                                   sim::LevelEntityRef const entity_index_value) {
        auto const& entity{level_entities[entity_index_value.index()]};
        if (entity.archetype == EntityArchetype::Fighter) {
            auto const fighter{fighter_spawns.unchecked_add_uninitialised()};
            fighter.entity_indices()[0] = entity_index_value;
            set_vector(fighter.locations(), 0, Vector3f{entity.position});
            set_vector(fighter.directions(), 0, forward_direction(Rotator3f{entity.rotation}));
            fighter.teams()[0] = entity.team;
        } else if (entity.archetype == EntityArchetype::CapitalShip) {
            auto const row{capital_end++};
            capital_events.entity_indices()[row] = entity_index_value;
            set_vector(capital_events.locations(), row, Vector3f{entity.position});
            auto const rotation{to_quaternion(Rotator3f{entity.rotation})};
            auto const rotations{capital_events.rotations()};
            rotations.xs()[row] = rotation.x();
            rotations.ys()[row] = rotation.y();
            rotations.zs()[row] = rotation.z();
            rotations.ws()[row] = rotation.w();
            capital_events.teams()[row] = entity.team;
            capital_events.healths()[row] = entity.health.value_or(capital_config.max_health).get();
            capital_events.initial_fighter_spawn_delays()[row] =
                entity.initial_spawn_delay.value_or(NonNegativeFinite<float>{});
            capital_events.fighter_spawn_cooldowns()[row] = entity.spawn_cooldown.value_or(
                NonNegativeFinite<float>::make(capital_config.spawn_delay));
        } else if (entity.archetype == EntityArchetype::StaticTurret) {
            auto const row{turret_end++};
            turret_events.entity_indices()[row] = entity_index_value;
            set_vector(turret_events.locations(), row, Vector3f{entity.position});
            auto const rotation{to_quaternion(Rotator3f{entity.rotation})};
            auto const rotations{turret_events.rotations()};
            rotations.xs()[row] = rotation.x();
            rotations.ys()[row] = rotation.y();
            rotations.zs()[row] = rotation.z();
            rotations.ws()[row] = rotation.w();
            turret_events.teams()[row] = entity.team;
            turret_events.healths()[row] = entity.health.value_or(turret_config.max_health).get();
            turret_events.laser_damages()[row] = entity.laser_damage.value_or(
                NonNegative<std::int32_t>::make(turret_config.laser.damage));
        }
    };

    auto const source_count{sources.size()};
    std::size_t first{};
    while (first < source_count) {
        auto const tick{sources[first].execution_tick};
        auto const fighter_offset{static_cast<std::int32_t>(fighter_spawns.size())};
        auto const capital_offset{capital_end};
        auto const turret_offset{turret_end};
        auto end{first};
        while (end < source_count && sources[end].execution_tick == tick) {
            append_entity(sim::LevelEntityRef{sources[end].source_index});
            ++end;
        }

        auto const group_offset{definitions.spawn_groups().size()};
        definitions.add_spawn_group(sim::EntityType::Fighter,
                                    fighter_offset,
                                    static_cast<std::int32_t>(fighter_spawns.size()) -
                                        fighter_offset);
        definitions.add_spawn_group(
            sim::EntityType::CapitalShip, capital_offset, capital_end - capital_offset);
        definitions.add_spawn_group(
            sim::EntityType::Turret, turret_offset, turret_end - turret_offset);
        auto const spawn{definitions.add_spawn_event(
            {group_offset, definitions.spawn_groups().size() - group_offset})};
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
    std::pmr::vector<sim::EventHandle> spawn_effects{&scratch};
    for (auto const& group : logic.spawn_groups) {
        auto const fighter_offset{static_cast<std::int32_t>(fighter_spawns.size())};
        auto const capital_offset{capital_end};
        auto const turret_offset{turret_end};
        for (auto const& id : group.entities) {
            append_entity(entity_index(definition, id));
        }
        auto const first_group{definitions.spawn_groups().size()};
        definitions.add_spawn_group(sim::EntityType::Fighter,
                                    fighter_offset,
                                    static_cast<std::int32_t>(fighter_spawns.size()) -
                                        fighter_offset);
        definitions.add_spawn_group(
            sim::EntityType::CapitalShip, capital_offset, capital_end - capital_offset);
        definitions.add_spawn_group(
            sim::EntityType::Turret, turret_offset, turret_end - turret_offset);
        spawn_effects.push_back(definitions.add_spawn_event(
            {first_group, definitions.spawn_groups().size() - first_group}));
    }
    auto const timers{output.timers.add(logic.timer_count, scratch)};
    std::unordered_map<EntityId, sim::LevelEntityRef> entities;
    for (std::uint32_t i{}; i < entity_count; ++i) {
        entities.emplace(level_entities[i].id, sim::LevelEntityRef{i});
    }
    std::pmr::vector<sim::ExprHandle> expressions(logic.expressions.size(), &scratch);
    output.conditions.append(
        logic.payloads, logic.expressions, {entities, timers, scratch}, expressions);

    for (auto const& latch : logic.latches) {
        output.conditions.add_latch({expressions[latch.when], expressions[latch.value]});
    }
    auto compile_effects{[&](std::span<EffectRef const> effects)
                             -> LevelCompilationResult<std::pmr::vector<sim::EventHandle>> {
        std::pmr::vector<sim::EventHandle> result{&scratch};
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
                        return ioj::err<LevelCompilationResult<std::pmr::vector<sim::EventHandle>>>(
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
