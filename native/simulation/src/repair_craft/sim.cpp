#include <ioj/sim/repair_craft/sim.h>

#include <ioj/column_math.h>
#include <ioj/rotator_math.h>
#include <ioj/sim/batch_operations.h>
#include <ioj/sim/beams/beam_types.h>
#include <ioj/sim/beams/energy_beams.h>
#include <ioj/sim/collision/entity_world_bounds.h>
#include <ioj/sim/damage_queue.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/levels/spawn_context.h>
#include <ioj/sim/phase_checks.h>
#include <ioj/sim/profiling.h>
#include <ioj/sim/tasks/task_manager.h>
#include <ioj/vector_value_math.h>

#include <algorithm>
#include <cassert>

namespace ioj::sim::repair_craft {
inline constexpr auto type{EntityType::RepairCraft};

static auto hull_gap(WorldAABB const& craft, WorldAABB const& capital) -> Vector3f {
    return component_max(capital.min - craft.max, Vector3f{}) -
           component_max(craft.min - capital.max, Vector3f{});
}

auto Sim::spawn(LevelRepairCraftSpawnEvents::CompactConstView const spawns, SpawnContext context)
    -> std::span<EntityId const> {
    assert(is_preparation_mutation_allowed(context.clock));
    auto const count{spawns.num()};
    entities_.add_defaulted(count);
    auto const rows{entities_.right(count)};
    auto const ids{rows.entity_ids()};
    auto const positions{spawns.view_locations().resolve()};
    auto const rotations{spawns.view_rotations().resolve()};
    auto const teams{spawns.teams()};
    std::ranges::copy(teams, rows.teams().begin());
    context.ledger.record_spawns(type, teams, spawns.healths(), ids);
    context.tables.health.initialise_entities<type>(ids, spawns.healths());
    context.tables.executors.initialise_entities<type>(ids);
    for (std::uint32_t row{}; row < count; ++row) {
        context.tables.locations.initialise(ids[row], Vector3d{positions[row]});
        context.tables.velocities.initialise(ids[row]);
        context.tables.orientations.initialise(
            ids[row], Quaternion4d{to_quaternion(rotation_at(rotations, row))});
    }

    return ids;
}

void Sim::publish(EntityTables& tables) const {
    auto const rows{entities_.const_view()};
    tables.publish<type>(rows.entity_ids(), rows.teams(), config_.health);
}

void Sim::think(EntityTables& tables, tasks::TaskManager const& manager, Health const ceiling) {
    SANDBOX_PROFILE_PHASE("repair_craft::Sim::think");
    auto const rows{entities_.view()};
    auto const ids{rows.entity_ids()};
    auto const targets{rows.target_ids()};
    auto const executors{tables.executors.view<type>()};
    auto const healths{tables.health.const_view<EntityType::CapitalShip>()};
    auto const count{rows.num()};
    for (std::uint32_t row{}; row < count; ++row) {
        auto const index{ids[row].index()};
        auto& current{executors.current_instructions[index]};
        auto& pending{executors.pending_tasks[index]};
        if (pending.is_valid()) {
            current = manager.first_instruction(pending);
            pending = {};
        }

        auto const instruction{manager.instruction(current)};
        targets[row] = {};
        if (instruction.kind() == tasks::InstructionKind::Repair) {
            auto const target{instruction.repair()};
            if (tables.lookups.has_live_handle(target) && healths.health(target) < ceiling) {
                targets[row] = target;
            } else {
                current = tasks::TaskManager::idle_instruction;
            }
        } else {
            assert(instruction.kind() == tasks::InstructionKind::Idle);
        }
    }
}

void Sim::apply_movement(float const dt,
                         EntityTables& tables,
                         collision::EntityAABBs const& bounds,
                         std::pmr::vector<EntityId>& moved) {
    auto const rows{entities_.view()};
    auto const ids{rows.entity_ids()};
    auto const targets{rows.target_ids()};
    auto const headings{tables.orientations.const_view<type>()};
    auto const positions{tables.locations.const_view<type>()};
    auto const velocities{tables.velocities.view<type>()};
    auto const cap_positions{tables.locations.const_view<EntityType::CapitalShip>()};
    auto const cap_velocities{tables.velocities.const_view<EntityType::CapitalShip>()};
    auto const cap_rotations{tables.orientations.const_view<EntityType::CapitalShip>()};
    auto const range{config_.repair_range.get()};
    auto const step{config_.speed.get() * dt};
    auto const in_range{rows.in_repair_range()};
    auto const pulse_starts{rows.view_pulse_starts().resolve()};
    auto const pulse_ends{rows.view_pulse_ends().resolve()};

    auto const count{rows.num()};
    for (std::uint32_t row{}; row < count; ++row) {
        auto const id{ids[row]};
        auto const target{targets[row]};
        in_range[row] = 0;
        velocities.set(id, {});
        if (!target.is_valid()) {
            continue;
        }

        auto const capital{collision::make_entity_world_bounds(
            bounds,
            EntityType::CapitalShip,
            Vector3f{cap_positions[target] + cap_velocities[target] * static_cast<double>(dt)},
            Quaternion4f{cap_rotations[target]})};
        auto position{positions[id]};
        auto const craft_bounds = [&](Quaternion4f heading) {
            return collision::make_entity_world_bounds(bounds, type, Vector3f{position}, heading);
        };
        auto gap{hull_gap(craft_bounds(Quaternion4f{headings[id]}), capital)};
        auto distance{size(gap)};
        if (distance > range) {
            auto const heading{to_quaternion(direction_to_rotation(gap))};
            tables.orientations.plan(id, Quaternion4d{heading});
            moved.push_back(id);
            gap = hull_gap(craft_bounds(heading), capital);
            distance = size(gap);
            if (distance > range) {
                auto const travel{std::min(step, distance - range)};
                auto const delta{Vector3d{gap} * (static_cast<double>(travel) / distance)};
                position += delta;
                velocities.set(id, delta / static_cast<double>(dt));
                if (travel < distance - range) {
                    continue;
                }
            }
        }

        auto const start{Vector3f{position}};
        auto const nearest{clamped(start, capital.min, capital.max)};
        auto const end{nearest == start ? (capital.min + capital.max) * 0.5f : nearest};
        in_range[row] = 1;
        set_vector(pulse_starts, row, start);
        set_vector(pulse_ends, row, end);
    }
}

void Sim::resolve(EntityTables& tables,
                  DamageResolution const& damage,
                  Health const ceiling,
                  std::pmr::vector<std::uint32_t>& removals,
                  EntityDeathInfo& deaths,
                  beams::EnergyBeams& energy_beams) {
    auto const healths{tables.health.view<type>()};
    resolve_damage_events(damage,
                          type,
                          config_.health,
                          tables.lookups.for_type(type),
                          tables.locations.rows(type),
                          healths,
                          removals,
                          deaths);

    auto const repair_amount{config_.repair_per_tick.get()};
    if (repair_amount == 0) {
        return;
    }

    auto const capital_health{tables.health.view<EntityType::CapitalShip>()};
    auto const repair = [&](EntityId craft, EntityId capital) {
        auto const health{capital_health.health(capital)};
        if (is_dead(healths.health(craft)) || is_dead(health) || health >= ceiling) {
            return false;
        }

        auto const amount{std::min(repair_amount, ceiling.value() - health.value())};
        capital_health.set_health(capital, Health{health.value() + amount});
        return true;
    };

    auto const rows{entities_.view()};
    auto const ids{rows.entity_ids()};
    auto const teams{rows.teams()};
    auto const beam_ids{rows.beam_ids()};
    auto const targets{rows.target_ids()};
    auto const in_range{rows.in_repair_range()};
    auto const pulse_starts{rows.view_pulse_starts().resolve()};
    auto const pulse_ends{rows.view_pulse_ends().resolve()};
    auto const count{rows.num()};
    for (std::uint32_t row{}; row < count; ++row) {
        auto const craft{ids[row]};
        auto& beam{beam_ids[row]};
        if (!in_range[row] || !repair(craft, targets[row])) {
            if (beam.is_valid()) {
                energy_beams.stop(beam);
                beam = {};
            }
            continue;
        }

        auto const start{vector_at(pulse_starts, row)};
        auto const end{vector_at(pulse_ends, row)};
        if (beam.is_valid()) {
            energy_beams.update_endpoints(beam, start, end);
        } else {
            beam = energy_beams.start(beams::BeamStyle::Repair, craft, {start, end, teams[row]});
        }
    }
}

void Sim::remove_entities(EntityTables& tables, std::pmr::vector<std::uint32_t>& removals) {
    if (removals.empty()) {
        return;
    }
    sort_removal_indices(removals);
    tables.lookups.for_type(type).retire_rows(entities_.const_view().entity_ids(), removals);
    entities_.remove_at_swap(removals);
    tables.gather_motion(type, entities_.const_view().entity_ids());
}
}
