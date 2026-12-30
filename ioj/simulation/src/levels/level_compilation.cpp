#include <ioj/sim/levels/level_compilation.h>

#include <ioj/expected.h>
#include <ioj/frame_array.h>
#include <ioj/index_span.h>
#include <ioj/rotator_math.h>
#include <ioj/sim/expressions/expr_compilation_context.h>
#include <ioj/sim/expressions/expr_handle.h>
#include <ioj/sim/levels/event_handle.h>
#include <ioj/sim/levels/level_event_manager.h>
#include <ioj/sim/levels/run_outcome.h>
#include <ioj/sim/time/sim_time.h>
#include <ioj/sim/vector_projections.h>
#include <ioj/virtual_array.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <memory_resource>
#include <span>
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
            compilation_error("Timer duration exceeds tick range"));
    }
    return ticks->get();
}

auto compile_level(LevelDefinition const& level,
                   sim::LevelSimInitData& output,
                   std::pmr::memory_resource& memory) -> LevelCompilationResult<void> {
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

    std::pmr::monotonic_buffer_resource scratch{&memory};
    auto const& logic{definition.logic()};
    std::pmr::unordered_set<EntityId> grouped{&scratch};
    for (auto const& group : logic.spawn_groups) {
        grouped.insert(group.entities.begin(), group.entities.end());
    }

    auto const level_entities{definition.entities()};
    VirtualArray<EventSource> sources;
    auto const entity_count{static_cast<std::uint32_t>(level_entities.size())};
    sources.reserve(entity_count);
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
    std::ranges::sort(sources, [](EventSource const& left, EventSource const& right) noexcept {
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

    auto& spawn_groups{definitions.spawn_groups()};
    spawn_groups.reset();
    spawn_groups.reserve(fighter_count + capital_count + turret_count);

    auto& fighter_spawns{definitions.fighter_spawns()};
    fighter_spawns.reset();
    fighter_spawns.reserve(fighter_count);

    auto& capital_spawns{definitions.capital_spawns()};
    capital_spawns.reset();
    capital_spawns.reserve(capital_count);
    capital_spawns.unchecked_add_uninitialised(capital_count);

    auto& turret_spawns{definitions.turret_spawns()};
    turret_spawns.reset();
    turret_spawns.reserve(turret_count);
    turret_spawns.unchecked_add_uninitialised(turret_count);

    auto const capital_locations{sim::locations(capital_spawns)};
    auto const capital_rotations{sim::rotations(capital_spawns)};
    auto const turret_locations{sim::locations(turret_spawns)};
    auto const turret_rotations{sim::rotations(turret_spawns)};
    std::int32_t capital_end{};
    std::int32_t turret_end{};

    auto const append_entity = [&](sim::LevelEntityRef const entity_index_value) noexcept {
        auto const& entity{level_entities[entity_index_value.index()]};
        if (entity.archetype == EntityArchetype::Fighter) {
            auto const row{fighter_spawns.unchecked_add_uninitialised(1)};
            fighter_spawns.entity_indices()[row] = entity_index_value;
            sim::locations(fighter_spawns).set(row, Vector3f{entity.position});
            sim::directions(fighter_spawns).set(row, forward_direction(Rotator3f{entity.rotation}));
            fighter_spawns.teams()[row] = entity.team;
        } else if (entity.archetype == EntityArchetype::CapitalShip) {
            auto const row{capital_end++};
            capital_spawns.entity_indices()[row] = entity_index_value;
            capital_locations.set(row, Vector3f{entity.position});
            capital_rotations.set(row, to_quaternion(Rotator3f{entity.rotation}));
            capital_spawns.teams()[row] = entity.team;
            capital_spawns.healths()[row] = entity.health.value_or(capital_config.max_health).get();
            capital_spawns.initial_fighter_spawn_delays()[row] =
                entity.initial_spawn_delay.value_or(NonNegativeFinite<float>{});
            capital_spawns.fighter_spawn_cooldowns()[row] = entity.spawn_cooldown.value_or(
                NonNegativeFinite<float>::make(capital_config.spawn_delay));
        } else if (entity.archetype == EntityArchetype::StaticTurret) {
            auto const row{turret_end++};
            turret_spawns.entity_indices()[row] = entity_index_value;
            turret_locations.set(row, Vector3f{entity.position});
            turret_rotations.set(row, to_quaternion(Rotator3f{entity.rotation}));
            turret_spawns.teams()[row] = entity.team;
            turret_spawns.healths()[row] = entity.health.value_or(turret_config.max_health).get();
            turret_spawns.laser_damages()[row] = entity.laser_damage.value_or(
                NonNegative<std::int32_t>::make(turret_config.laser.damage));
        }
    };

    auto const source_count{sources.size()};
    std::uint32_t first{};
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

        auto const group_offset{spawn_groups.size()};
        definitions.add_spawn_group(sim::EntityType::Fighter,
                                    fighter_offset,
                                    static_cast<std::int32_t>(fighter_spawns.size()) -
                                        fighter_offset);
        definitions.add_spawn_group(
            sim::EntityType::CapitalShip, capital_offset, capital_end - capital_offset);
        definitions.add_spawn_group(
            sim::EntityType::Turret, turret_offset, turret_end - turret_offset);
        auto const spawn{definitions.add_spawn_event(
            IndexSpan::from_half_open(group_offset, spawn_groups.size()))};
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

    VirtualArray<sim::EventHandle> spawn_effects;
    spawn_effects.reserve(static_cast<std::uint32_t>(logic.spawn_groups.size()));
    for (auto const& group : logic.spawn_groups) {
        auto const fighter_offset{static_cast<std::int32_t>(fighter_spawns.size())};
        auto const capital_offset{capital_end};
        auto const turret_offset{turret_end};
        for (auto const& id : group.entities) {
            append_entity(entity_index(definition, id));
        }
        auto const first_group{spawn_groups.size()};
        definitions.add_spawn_group(sim::EntityType::Fighter,
                                    fighter_offset,
                                    static_cast<std::int32_t>(fighter_spawns.size()) -
                                        fighter_offset);
        definitions.add_spawn_group(
            sim::EntityType::CapitalShip, capital_offset, capital_end - capital_offset);
        definitions.add_spawn_group(
            sim::EntityType::Turret, turret_offset, turret_end - turret_offset);
        spawn_effects.push_back(definitions.add_spawn_event(
            IndexSpan::from_half_open(first_group, spawn_groups.size())));
    }
    FrameArray<sim::TimerHandle> timers;
    timers.set_num(logic.timer_count);
    output.timers.add(timers.view());

    std::unordered_map<EntityId, sim::LevelEntityRef> entities;
    for (std::uint32_t i{}; i < entity_count; ++i) {
        entities.emplace(level_entities[i].id, sim::LevelEntityRef{i});
    }

    VirtualArray<sim::ExprHandle> expressions;
    expressions.add_defaulted(static_cast<std::uint32_t>(logic.expressions.size()));
    output.conditions.append(
        logic.payloads, logic.expressions, {entities, timers.view()}, expressions);

    for (auto const& latch : logic.latches) {
        output.conditions.add_latch({expressions[latch.when], expressions[latch.value]});
    }

    auto compile_effects{[&](std::span<EffectRef const> effects,
                             VirtualArray<sim::EventHandle>& result) -> Result {
        result.clear();
        result.reserve(static_cast<std::uint32_t>(effects.size()));
        for (auto const effect : effects) {
            auto const row{effect.index()};
            switch (effect.kind()) {
                case EffectKind::Win:
                    result.push_back(sim::EventHandle::make_stop_run(
                        sim::RunOutcome::make_won(logic.payloads.wins[row].team)));
                    break;
                case EffectKind::ChangePoints:
                    result.push_back(
                        definitions.add_change_points_event(logic.payloads.points_changes[row]));
                    break;
                case EffectKind::Stop:
                    result.push_back(
                        sim::EventHandle::make_stop_run(sim::RunOutcome::make_finished()));
                    break;
                case EffectKind::Spawn:
                    result.push_back(spawn_effects[logic.payloads.spawns[row].group]);
                    break;
                case EffectKind::StartTimer: {
                    auto const& start{logic.payloads.timer_starts[row]};
                    auto duration{compile_timer_duration(Duration::make(start.seconds), tick_rate)};
                    if (!duration) {
                        return ioj::err<Result>(std::move(duration.error()));
                    }
                    result.push_back(
                        definitions.add_start_timer_event({timers[start.timer], *duration}));
                    break;
                }
            }
        }
        return {};
    }};

    VirtualArray<sim::EventHandle> effects;
    if (auto initial{compile_effects(logic.initial_effects, effects)}; !initial) {
        return initial;
    }

    for (auto const event : effects) {
        definitions.enqueue(event);
    }

    for (auto const& rule : logic.rules) {
        if (auto compiled{compile_effects(rule.effects, effects)}; !compiled) {
            return compiled;
        }

        definitions.add_trigger(expressions[rule.when], effects);
    }
    return {};
}
} // namespace levels
