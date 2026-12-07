#include <ioj/sim/tasks/task_manager.h>

#include "attack_flank.h"
#include "economic_valuation.h"
#include <ioj/enum_array.h>
#include <ioj/enum_traits.h>
#include <ioj/require.h>
#include <ioj/sim/capital_ships/sim.h>
#include <ioj/sim/entities/entity_identity_layout.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/expressions/condition_manager.h>
#include <ioj/sim/expressions/expr_handle.h>
#include <ioj/sim/infrastructure/economy.h>
#include <ioj/sim/levels/level_event_manager.h>
#include <ioj/sim/profiling.h>
#include <ioj/sim/sim_clock.h>
#include <ioj/sim/tasks/defence_planner.h>
#include <ioj/sim/tasks/entity_force.h>
#include <ioj/sim/tasks/executor_table.h>
#include <ioj/sim/tasks/kill_points.h>
#include <ioj/sim/tasks/task_allocation_context.h>
#include <ioj/team_relationships.h>
#include <ioj/vector_value_math.h>

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <limits>
#include <memory_resource>
#include <span>
#include <vector>

namespace ioj::sim::tasks {

[[nodiscard]] constexpr auto fits_instruction_range(std::size_t const first,
                                                    std::size_t const count) noexcept -> bool {
    return first < InstructionHandle::invalid_value &&
           count <= InstructionHandle::invalid_value - first;
}

[[nodiscard]] constexpr auto is_valid_task_index(std::size_t const index) noexcept -> bool {
    return index < TaskId::invalid_value;
}

/* **************************************** */
// Lifecycle
/* **************************************** */
TaskManager::TaskManager(std::pmr::memory_resource& resource)
    : instructions_{&resource}
    , task_entries_{&resource}
    , task_values_{&resource}
    , power_node_attack_bonuses_{&resource}
    , active_tasks_{make_enum_array<Team>(
          [&resource] { return std::pmr::vector<TaskId>{&resource}; })}
    , squads_{resource}
    , influence_grid_{resource}
    , capital_cohesion_{resource}
    , squad_orders_{&resource}
    , squad_flanks_{&resource}
    , economic_guards_{&resource}
    , squad_defence_cells_{&resource}
    , defence_tasks_{make_enum_array<Team>(
          [&resource] { return std::pmr::vector<DefenceTask>{&resource}; })}
    , capital_repair_tasks_{&resource}
    , missile_orders_{&resource} {
    static_cast<void>(add_task({Instruction::make_idle(), jump_to_idle}));
}
void TaskManager::configure_aggression(double half_life_seconds, double half_saturation) {
    require(std::isfinite(half_life_seconds) && half_life_seconds > 0.,
            "Aggression half-life must be finite and positive");
    require(std::isfinite(half_saturation) && half_saturation > 0.,
            "Aggression half-saturation must be finite and positive");
    aggression_half_life_seconds_ = half_life_seconds;
    aggression_half_saturation_ = half_saturation;
}

/* **************************************** */
// Task registration
/* **************************************** */
auto TaskManager::add_task(std::span<Instruction const> const instructions) -> TaskId {
    require(!instructions.empty() && instructions.back() == jump_to_idle,
            "Task instructions must end with Jump 0");

    auto const first{instructions_.size()};
    assert(fits_instruction_range(first, instructions.size()));

    auto const index{task_entries_.size()};
    assert(is_valid_task_index(index));

    instructions_.insert(instructions_.end(), instructions.begin(), instructions.end());
    task_entries_.push_back(InstructionHandle{static_cast<InstructionHandle::storage_type>(first)});
    task_values_.push_back(0);

    return TaskId{static_cast<TaskId::storage_type>(index)};
}
auto TaskManager::defence_task(Team const team, std::size_t const cell) -> TaskId {
    auto& tasks{defence_tasks_[team]};
    auto const existing{std::ranges::find(tasks, cell, &DefenceTask::cell)};
    TaskId task;
    if (existing == tasks.end()) {
        task = add_task(
            {Instruction::make_move_to(MoveTo{static_cast<std::uint32_t>(cell)}), jump_to_idle});
        tasks.push_back({cell, task});
    } else {
        task = existing->id;
    }
    auto const deficit{influence_grid_.field_values(InfluenceField::ProtectionDeficit, team)[cell]};
    task_values_[task.index()] = static_cast<TaskValue>(std::max(1.f, deficit));
    return task;
}

auto TaskManager::add_task(std::initializer_list<Instruction> const instructions) -> TaskId {
    return add_task(std::span<Instruction const>{instructions.begin(), instructions.size()});
}
auto TaskManager::attack_task(SquadFlank& flank,
                              FighterSquad const& squad,
                              EntityId const target,
                              Vector3d const target_position,
                              TaskId const direct_task) -> TaskId {
    if (flank.target != target) {
        auto const waypoint{
            attack_flank_cell(influence_grid_, squad.team, squad.centre, target_position)};
        if (!waypoint) {
            flank.target = {};
            return direct_task;
        }

        auto const move{Instruction::make_move_through_cell(MoveTo{*waypoint})};
        auto const kill{Instruction::make_kill(target)};
        if (flank.program.is_valid()) {
            auto const entry{first_instruction(flank.program).index()};
            instructions_[entry] = move;
            instructions_[entry + 1] = kill;
        } else {
            flank.program = add_task({move, kill, jump_to_idle});
        }
        flank.target = target;
    }

    task_values_[flank.program.index()] = task_value(direct_task);
    return flank.program;
}

/* **************************************** */
// Planning and allocation
/* **************************************** */
namespace task_manager_detail {
using TaskValue = TaskManager::TaskValue;

struct KillTarget {
    auto value_for(Team const team) const -> TaskValue {
        auto const objective{objective_values[team]};
        if (objective < 0) {
            return objective;
        }

        auto const retaliation{retaliation_values[team]};
        if (objective > 0) {
            return objective + retaliation;
        }

        return kill_points[id.entity_type()] + retaliation + economic_bonus;
    }

    EntityId id;
    Team owner;
    TaskValue economic_bonus{};
    TeamArray<TaskId> tasks{};
    TeamArray<TaskValue> objective_values{};
    TeamArray<TaskValue> retaliation_values{};
    TeamArray<bool> assigned{};
    TeamArray<TaskValue> assigned_values{};
};

auto discover_targets(EntityLedger const& ledger, std::pmr::memory_resource& scratch)
    -> std::pmr::vector<KillTarget> {
    SANDBOX_PROFILE_PHASE("TaskManager/Discover targets");
    std::pmr::vector<KillTarget> targets{&scratch};
    targets.reserve(static_cast<std::size_t>(ledger.count_alive()));
    auto const history{ledger.history()};
    auto const life_states{history.life_state()};
    auto const teams{history.teams()};
    auto const& issued{ledger.issued_counts()};

    // Type then ordinal is the packed EntityId order, also used to break allocation ties.
    for (auto const type : entity_type_damageable_values) {
        if (is_unowned(type)) {
            continue;
        }
        auto const offset{entity_identity_offsets[type]};
        auto const count{issued[type]};
        for (std::uint32_t index{}; index < count; ++index) {
            auto const row{offset + index};
            if (life_states[row] == LifeState::Alive) {
                targets.emplace_back(EntityId{index, type}, teams[row]);
            }
        }
    }

    return targets;
}

auto find_target(std::span<KillTarget> const targets, EntityId const id) -> KillTarget* {
    auto const it{std::ranges::lower_bound(targets, id, {}, &KillTarget::id)};
    return it != targets.end() && it->id == id ? &*it : nullptr;
}

struct RepairAssignment {
    EntityId craft;
    Team team;
    EntityId capital{};
};

struct DamagedCapital {
    EntityId id;
    Team team;
    Health health;
};

auto plan_repairs(TaskAllocationContext const ctx, std::span<KillTarget const> const live_targets)
    -> std::pmr::vector<RepairAssignment> {
    SANDBOX_PROFILE_PHASE("TaskManager/Plan repairs");
    std::pmr::vector<RepairAssignment> assignments{&ctx.scratch_resource};
    std::pmr::vector<DamagedCapital> capitals{&ctx.scratch_resource};
    auto const& tables{ctx.level.entity_tables()};
    auto const capital_health{tables.health.const_view<EntityType::CapitalShip>()};
    auto const ceiling{ctx.level.capitals().repair_ceiling()};
    for (auto const& target : live_targets) {
        switch (target.id.entity_type()) {
            case EntityType::RepairCraft:
                assignments.push_back({target.id, target.owner});
                break;
            case EntityType::CapitalShip: {
                auto const health{capital_health.health(target.id)};
                if (health < ceiling) {
                    capitals.push_back({target.id, target.owner, health});
                }
                break;
            }
            default:
                break;
        }
    }

    // Capitals share one configured maximum, so raw health orders their percentages.
    std::ranges::sort(capitals, [](DamagedCapital const& lhs, DamagedCapital const& rhs) {
        return lhs.health == rhs.health ? lhs.id < rhs.id : lhs.health < rhs.health;
    });

    auto const craft_positions{tables.locations.const_view<EntityType::RepairCraft>()};
    auto const capital_positions{tables.locations.const_view<EntityType::CapitalShip>()};
    bool assigned{};
    do {
        assigned = false;
        for (auto const& capital : capitals) {
            auto const position{capital_positions[capital.id]};
            RepairAssignment* nearest{};
            auto best_distance{std::numeric_limits<double>::infinity()};
            for (auto& candidate : assignments) {
                if (candidate.team != capital.team || candidate.capital.is_valid()) {
                    continue;
                }

                auto const distance{size_squared(craft_positions[candidate.craft] - position)};
                if (distance < best_distance) {
                    // Discovery visits craft in stable ID order, breaking equal-distance ties.
                    nearest = &candidate;
                    best_distance = distance;
                }
            }
            if (nearest) {
                nearest->capital = capital.id;
                assigned = true;
            }
        }
    } while (assigned);
    return assignments;
}

void value_retaliation(EntityLedger const& ledger,
                       TeamRelationships const& relationships,
                       std::span<KillTarget> const targets) {
    auto const teams{ledger.history().teams()};
    for (auto const kill : ledger.combat_kills()) {
        auto* const attacker{find_target(targets, kill.killer)};
        if (attacker == nullptr || is_unowned(kill.victim.entity_type())) {
            continue;
        }

        auto const victim_team{teams[ledger.history_index(kill.victim)]};
        if (relationships.hostile(attacker->owner, victim_team)) {
            attacker->retaliation_values[victim_team] += kill_points[kill.victim.entity_type()];
        }
    }
}

void value_economic_targets(Economy const& economy,
                            std::span<std::uint32_t const> power_node_bonuses,
                            std::span<KillTarget> targets) {
    for (auto& target : targets) {
        if (target.id.entity_type() == EntityType::PowerNode) {
            target.economic_bonus = power_node_bonuses[target.id.index()];
        } else if (target.id.entity_type() == EntityType::Transport) {
            auto const source{economy.cargo_source(target.id)};
            if (source.is_valid() && source.entity_type() == EntityType::ResourceDeposit) {
                target.economic_bonus = economy.shipment_value(target.id);
            }
        }
    }
}

void collect_objective_targets(ExprHandle const condition,
                               TaskAllocationContext const ctx,
                               std::pmr::vector<ExprHandle>& pending_exprs,
                               std::pmr::vector<ExprHandle>& visited_exprs,
                               std::pmr::vector<EntityId>& targets) {
    pending_exprs.clear();
    visited_exprs.clear();
    targets.clear();
    pending_exprs.push_back(condition);

    while (!pending_exprs.empty()) {
        auto const expression{pending_exprs.back()};
        pending_exprs.pop_back();
        if (std::ranges::contains(visited_exprs, expression)) {
            continue;
        }

        visited_exprs.push_back(expression);
        auto const expr_kind{expression.kind()};
        switch (expr_kind) {
            case ExprKind::All:
            case ExprKind::Any: {
                // Each popped expression selects its own children.
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-loop-view-accessor-call"
#endif
                auto const children{ctx.conditions.children(expression)};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
                pending_exprs.insert(pending_exprs.end(), children.rbegin(), children.rend());
                break;
            }
            case ExprKind::LatchedTrue:
                pending_exprs.push_back(ctx.conditions.latched_true_value(expression));
                break;
            case ExprKind::EntityDestroyed: {
                auto const entity{ctx.conditions.destroyed_entity(expression)};
                auto const target{ctx.entities[entity.index()]};
                if (target.is_valid() && !std::ranges::contains(targets, target)) {
                    targets.push_back(target);
                }
                break;
            }
            default:
                break;
        }
    }
}

void value_objectives(TaskAllocationContext const ctx, std::span<KillTarget> const targets) {
    auto* const scratch{&ctx.scratch_resource};
    std::pmr::vector<ExprHandle> pending_exprs{scratch};
    std::pmr::vector<ExprHandle> visited_exprs{scratch};
    std::pmr::vector<EntityId> objective_targets{scratch};
    auto const triggers{ctx.events.triggers()};
    auto const trigger_events{ctx.events.trigger_events()};

    for (auto const index : ctx.events.active_triggers()) {
        auto const trigger{triggers[index]};
        TeamArray<TaskValue> contributions{};
        auto const end{trigger.events.offset + trigger.events.count};
        for (auto i{trigger.events.offset}; i < end; ++i) {
            auto const event{trigger_events[i]};
            auto const kind{event.kind()};
            if (kind == EventKind::Win) {
                constexpr TaskValue win_value{1000};
                contributions[ctx.events.win_event(event).winner] += win_value;
            } else if (kind == EventKind::ChangePoints) {
                auto const change{ctx.events.change_points_event(event)};
                contributions[change.team] += change.delta;
            }

            if (is_terminal(kind)) {
                break;
            }
        }

        if (std::ranges::all_of(contributions, [](TaskValue value) { return value == 0; })) {
            continue;
        }

        collect_objective_targets(
            trigger.condition, ctx, pending_exprs, visited_exprs, objective_targets);
        for (auto const id : objective_targets) {
            if (auto* const target{find_target(targets, id)}) {
                for (auto const team : EnumTraits<Team>::values) {
                    target->objective_values[team] += contributions[team];
                }
            }
        }
    }
}

void plan_missile_orders(TaskAllocationContext ctx,
                         std::span<KillTarget const> targets,
                         EnumArray<double, Team, Team> const& aggression_multipliers,
                         std::pmr::vector<ordnance::MissileOrder>& orders) {
    auto const& locations{ctx.level.entity_tables().locations};
    auto const& relations{ctx.level.relationships()};
    for (auto const& platform : ctx.ready_platforms) {
        EntityId best{};
        double best_priority{};
        bool best_is_scripted{};
        auto best_distance{std::numeric_limits<double>::infinity()};
        for (auto const& target : targets) {
            if (target.id.entity_type() == EntityType::Missile ||
                !relations.hostile(platform.team, target.owner)) {
                continue;
            }
            auto const value{target.value_for(platform.team)};
            auto const scripted{target.objective_values[platform.team] > 0};
            if (value <= 0 || (!scripted && best_is_scripted)) {
                continue;
            }
            auto const multiplier{scripted ? 1.
                                           : aggression_multipliers[platform.team, target.owner]};
            auto const priority{static_cast<double>(value) * multiplier};
            auto const position{locations.const_view(target.id.entity_type())[target.id]};
            auto const distance{size_squared(position - platform.position)};
            if (distance <= platform.range_squared &&
                ((scripted && !best_is_scripted) || priority > best_priority ||
                 (priority == best_priority &&
                  (distance < best_distance || (distance == best_distance && target.id < best))))) {
                best = target.id;
                best_priority = priority;
                best_is_scripted = scripted;
                best_distance = distance;
            }
        }
        if (best.is_valid()) {
            orders.push_back({platform.launcher, best});
        }
    }
}

enum class AttackTier { Scripted, Shipment, Ordinary };

struct KillObjective {
    auto tier(Team team) const -> AttackTier {
        if (scripted_values[team] > 0) {
            return AttackTier::Scripted;
        }
        auto const& target{*members[0]};
        return target.id.entity_type() == EntityType::Transport && target.economic_bonus > 0
                 ? AttackTier::Shipment
                 : AttackTier::Ordinary;
    }

    auto value(Team team) const -> TaskValue {
        return tier(team) == AttackTier::Scripted ? scripted_values[team] : values[team];
    }

    auto needs_force(Team team, AttackTier requested, TeamRelationships const& relationships) const
        -> bool {
        return tier(team) == requested && relationships.hostile(team, owner) && value(team) > 0 &&
               committed[team] < 2 * force;
    }

    void add(KillTarget& target) {
        members[count++] = &target;
        force += entity_force[target.id.entity_type()];
        for (auto const team : EnumTraits<Team>::values) {
            auto const points{target.value_for(team)};
            values[team] += points;
            if (target.objective_values[team] > 0) {
                scripted_values[team] += points;
            }
        }
    }

    KillObjectiveId id;
    Team owner;
    std::array<KillTarget*, FighterSquad::capacity> members{};
    std::uint32_t count{};
    std::uint32_t force{};
    TeamArray<TaskValue> values{};
    TeamArray<TaskValue> scripted_values{};
    TeamArray<std::uint32_t> committed{};
};

auto group_objectives(std::span<KillTarget> const targets,
                      std::span<FighterSquad const> const squads,
                      std::pmr::memory_resource& scratch) -> std::pmr::vector<KillObjective> {
    SANDBOX_PROFILE_PHASE("TaskManager/Group objectives");
    auto const squad_count{squads.size()};
    std::pmr::vector<KillObjective> objectives{&scratch};
    for (auto& target : targets) {
        if (target.id.entity_type() != EntityType::Fighter) {
            objectives.emplace_back(KillObjectiveId{.entity = target.id}, target.owner).add(target);
        }
    }

    for (std::size_t index{}; index < squad_count; ++index) {
        auto const& squad{squads[index]};
        if (squad.count == 0) {
            continue;
        }

        auto& objective{objectives.emplace_back(KillObjectiveId{.squad = index}, squad.team)};
        for (auto const member : squad.live_members()) {
            auto* const target{find_target(targets, member)};
            assert(target);
            objective.add(*target);
        }
    }
    return objectives;
}

struct GuardOrder {
    std::size_t cell{std::dynamic_extent};
    KillTarget* threat{};
    EntityId hauler{};
};

auto nearest_guard_threat(TaskAllocationContext ctx,
                          std::span<KillTarget> targets,
                          Team team,
                          Vector3d centre,
                          double radius) -> KillTarget* {
    KillTarget* nearest{};
    auto distance{radius * radius};
    auto const& locations{ctx.level.entity_tables().locations};
    for (auto& target : targets) {
        auto const type{target.id.entity_type()};
        switch (type) {
            case EntityType::Turret:
            case EntityType::MissilePlatform:
                if (!ctx.level.economy().powered(target.id)) {
                    continue;
                }
                break;
            case EntityType::CapitalShip:
            case EntityType::Fighter:
            case EntityType::PlayerShip:
            case EntityType::TubeSpinner:
                break;
            default:
                continue;
        }
        if (!ctx.level.relationships().hostile(team, target.owner) ||
            target.objective_values[team] < 0) {
            continue;
        }

        auto const squared{size_squared(locations.const_view(type)[target.id] - centre)};
        if (squared < distance) {
            distance = squared;
            nearest = &target;
        }
    }
    return nearest;
}

void plan_economic_guards(TaskAllocationContext ctx,
                          InfluenceGrid const& grid,
                          std::span<FighterSquad const> squads,
                          std::span<KillTarget> targets,
                          std::span<KillObjective* const> objective_orders,
                          std::span<EconomicGuardSite> sites,
                          std::span<std::size_t const> previous,
                          std::span<GuardOrder> guards,
                          TeamArray<EconomicStats>& stats) {
    if (sites.empty()) {
        return;
    }

    auto const squad_count{squads.size()};
    auto const cell_size{grid.cell_size()};
    auto const radius{std::max({cell_size.x(), cell_size.y(), cell_size.z()})};
    auto const& relations{ctx.level.relationships()};
    for (auto team : EnumTraits<Team>::values) {
        auto const combat{grid.field_values(InfluenceField::CombatStrength, team)};
        auto const fighters{grid.field_values(InfluenceField::FighterStrength, team)};
        for (auto& site : sites) {
            if (site.team == team) {
                // All fighters are mobile. Only assigned guards provide lasting fighter cover.
                site.coverage = combat[site.cell] - fighters[site.cell];
            } else if (relations.hostile(site.team, team)) {
                site.hostile_force += combat[site.cell];
            }
        }
    }
    for (auto& site : sites) {
        // Scale the income-derived force by nearby hostile squad equivalents.
        site.demand *= 1.f + site.hostile_force / FighterSquad::capacity;
    }

    auto const adjust_available = [&](std::size_t index, float force) {
        auto const& squad{squads[index]};
        auto const source{grid.cell_index(squad.centre)};
        for (auto& site : sites) {
            if (site.team != squad.team) {
                continue;
            }
            if (previous[index] == site.cell) {
                if (force > 0.f) {
                    ++site.returning_squads;
                } else {
                    --site.returning_squads;
                }
            } else if (source) {
                site.available_fighters += force * grid.contribution_weight(*source, site.cell);
            }
        }
    };
    for (auto team : EnumTraits<Team>::values) {
        std::size_t available{};
        for (std::size_t index{}; index < squad_count; ++index) {
            if (squads[index].count && squads[index].team == team && !objective_orders[index]) {
                ++available;
                adjust_available(
                    index,
                    static_cast<float>(squads[index].count * entity_force[EntityType::Fighter]));
            }
        }
        auto const quiet_budget{(available + 1) / 2};
        for (std::size_t guard{}; guard < available; ++guard) {
            EconomicGuardSite* best{};
            float best_priority{};
            for (auto& site : sites) {
                if (site.team != team || (guard >= quiet_budget && site.hostile_force == 0.f)) {
                    continue;
                }
                // Retain a working assignment while its uncovered demand is within 20% of the best.
                auto const retention{site.returning_squads ? 1.25f : 1.f};
                auto const priority{retention * (site.demand - site.coverage) /
                                    (1.f + site.available_fighters / FighterSquad::capacity)};
                if (priority > best_priority) {
                    best = &site;
                    best_priority = priority;
                }
            }
            if (!best) {
                break;
            }

            auto const destination{grid.cell_centre(best->cell)};
            auto distance{std::numeric_limits<double>::infinity()};
            auto nearest{std::dynamic_extent};
            bool returning{};
            for (std::size_t i{}; i < squad_count; ++i) {
                if (squads[i].count && squads[i].team == team && !objective_orders[i] &&
                    guards[i].cell == std::dynamic_extent) {
                    auto const squared{size_squared(squads[i].centre - destination)};
                    auto const same_cell{previous[i] == best->cell};
                    if ((same_cell && !returning) ||
                        (same_cell == returning && squared < distance)) {
                        nearest = i;
                        distance = squared;
                        returning = same_cell;
                    }
                }
            }

            assert(nearest != std::dynamic_extent);
            auto const force{
                static_cast<float>(squads[nearest].count * entity_force[EntityType::Fighter])};
            guards[nearest] = {best->cell,
                               nearest_guard_threat(ctx, targets, team, destination, radius),
                               best->hauler};
            adjust_available(nearest, -force);
            best->committed += force;
            ++stats[team].guard_squads;
            for (auto& site : sites) {
                if (site.team == team) {
                    site.coverage += force * grid.contribution_weight(best->cell, site.cell);
                }
            }
        }
    }
}

void plan_squad_orders(std::span<FighterSquad const> squads,
                       std::span<KillObjectiveId const> previous,
                       std::span<KillObjective> objectives,
                       std::span<GuardOrder const> guards,
                       std::span<KillObjective*> plan,
                       AttackTier tier,
                       EnumArray<double, Team, Team> const& aggression_multipliers,
                       TeamRelationships const& relationships) {
    auto const squad_count{squads.size()};
    {
        SANDBOX_PROFILE_PHASE("TaskManager/Retain squad orders");
        for (std::size_t index{}; index < squad_count; ++index) {
            auto const& squad{squads[index]};
            if (squad.count == 0 || plan[index] || guards[index].cell != std::dynamic_extent ||
                previous[index] == KillObjectiveId{}) {
                continue;
            }

            auto const objective{
                std::ranges::find(objectives, previous[index], &KillObjective::id)};
            if (objective != objectives.end() &&
                objective->needs_force(squad.team, tier, relationships)) {
                plan[index] = &*objective;
                objective->committed[squad.team] += squad.count * entity_force[EntityType::Fighter];
            }
        }
    }

    {
        SANDBOX_PROFILE_PHASE("TaskManager/Fill unassigned squads");
        for (std::size_t index{}; index < squad_count; ++index) {
            auto const& squad{squads[index]};
            if (squad.count == 0 || guards[index].cell != std::dynamic_extent || plan[index]) {
                continue;
            }

            double best_priority{};
            for (auto& objective : objectives) {
                if (!objective.needs_force(squad.team, tier, relationships)) {
                    continue;
                }

                auto const multiplier{tier == AttackTier::Scripted
                                          ? 1.
                                          : aggression_multipliers[squad.team, objective.owner]};
                auto const priority{static_cast<double>(objective.value(squad.team)) * multiplier /
                                    (1 + objective.committed[squad.team])};
                if (priority > best_priority) {
                    best_priority = priority;
                    plan[index] = &objective;
                }
            }

            if (auto* const best{plan[index]}) {
                best->committed[squad.team] += squad.count * entity_force[EntityType::Fighter];
            }
        }
    }
}

auto select_member(KillObjective const& objective,
                   FighterSquad const& attackers,
                   LocationTable::const_view_type const locations) -> KillTarget& {
    if (objective.id.entity.is_valid()) {
        return *objective.members.front();
    }

    KillTarget* best{};
    TaskValue best_value{};
    double best_distance{};
    for (std::uint32_t i{}; i < objective.count; ++i) {
        auto* const member{objective.members[i]};
        auto const value{member->value_for(attackers.team)};
        if (value <= 0 || (objective.tier(attackers.team) == AttackTier::Scripted &&
                           member->objective_values[attackers.team] <= 0)) {
            continue;
        }

        auto const distance{size_squared(locations[member->id] - attackers.centre)};
        if (value > best_value ||
            (value == best_value &&
             (distance < best_distance || (distance == best_distance && member->id < best->id)))) {
            best = member;
            best_value = value;
            best_distance = distance;
        }
    }

    assert(best);
    return *best;
}
}

auto TaskManager::update_aggression(TaskAllocationContext const ctx)
    -> EnumArray<double, Team, Team> {
    SANDBOX_PROFILE_PHASE("TaskManager/Update aggression");
    auto const& ledger{ctx.level.entity_ledger()};
    auto const& relationships{ctx.level.relationships()};
    auto const now{ctx.level.clock().simulation_time()};
    auto const decay{std::exp2(-(now - previous_aggression_time_) / aggression_half_life_seconds_)};
    previous_aggression_time_ = now;

    auto const kills{ledger.combat_kills()};
    auto const teams{ledger.history().teams()};
    EnumArray<double, Team, Team> kill_bonuses{};
    for (auto const kill : kills.subspan(accounted_kills_)) {
        auto const victim{teams[ledger.history_index(kill.victim)]};
        auto const attacker{teams[ledger.history_index(kill.killer)]};
        kill_bonuses[victim, attacker] +=
            aggression_points_per_kill_point *
            static_cast<double>(kill_points[kill.victim.entity_type()]);
    }
    accounted_kills_ = kills.size();

    auto const& damage_totals{ledger.damage_aggression_totals()};
    EnumArray<double, Team, Team> multipliers{};
    for (auto const victim : EnumTraits<Team>::values) {
        for (auto const attacker : EnumTraits<Team>::values) {
            auto& score{aggression_scores_[victim, attacker]};
            if (victim != attacker && relationships.hostile(victim, attacker)) {
                auto const damage{damage_totals[victim, attacker] -
                                  previous_damage_totals_[victim, attacker]};
                score = std::min(static_cast<double>(std::numeric_limits<std::uint32_t>::max()),
                                 score * decay + damage + kill_bonuses[victim, attacker]);
            } else {
                score = 0.;
            }

            aggression_[victim][attacker] = static_cast<std::uint32_t>(std::round(score));
            multipliers[victim, attacker] = 1. + score / (score + aggression_half_saturation_);
        }
    }
    previous_damage_totals_ = damage_totals;
    return multipliers;
}
void TaskManager::allocate(TaskAllocationContext const ctx) {
    missile_orders_.clear();
    --allocation_countdown_;
    if (allocation_countdown_ != 0) {
        return;
    }

    SANDBOX_PROFILE_PHASE("TaskManager::allocate");
    allocation_countdown_ = allocation_period_ticks;
    auto const& ledger{ctx.level.entity_ledger()};
    auto const& locations{ctx.level.entity_tables().locations};
    {
        SANDBOX_PROFILE_PHASE("TaskManager/Measure spatial influence");
        influence_grid_.measure(ledger, ctx.level.entity_tables());
        influence_grid_.update_combat_losses(ledger, ctx.level.relationships(), ctx.level.clock());
    }
    {
        SANDBOX_PROFILE_PHASE("TaskManager/Calculate influence");
        influence_grid_.calculate_influence();
    }
    {
        SANDBOX_PROFILE_PHASE("TaskManager/Plan capital cohesion");
        capital_cohesion_.plan(ctx.level, influence_grid_);
    }
    {
        SANDBOX_PROFILE_PHASE("TaskManager/Reconcile fighter squads");
        squads_.reconcile(ledger, locations);
    }
    auto const squads{squads_.squads()};
    auto const squad_count{squads.size()};

    auto targets{task_manager_detail::discover_targets(ledger, ctx.scratch_resource)};
    auto const& relationships{ctx.level.relationships()};
    auto const aggression_multipliers{update_aggression(ctx)};
    {
        SANDBOX_PROFILE_PHASE("TaskManager/Value retaliation and objectives");
        task_manager_detail::value_retaliation(ledger, relationships, targets);
        task_manager_detail::value_objectives(ctx, targets);
    }
    auto guard_sites{value_economy(ctx.level,
                                   influence_grid_,
                                   economic_stats_,
                                   power_node_attack_bonuses_,
                                   ctx.scratch_resource)};
    {
        SANDBOX_PROFILE_PHASE("TaskManager/Value economic targets");
        task_manager_detail::value_economic_targets(
            ctx.level.economy(), power_node_attack_bonuses_, targets);
    }
    {
        SANDBOX_PROFILE_PHASE("TaskManager/Plan missile orders");
        task_manager_detail::plan_missile_orders(
            ctx, targets, aggression_multipliers, missile_orders_);
    }
    auto objectives{task_manager_detail::group_objectives(targets, squads, ctx.scratch_resource)};

    squad_orders_.resize(squad_count);
    squad_flanks_.resize(squad_count);
    economic_guards_.resize(squad_count);
    std::pmr::vector<task_manager_detail::KillObjective*> plan(
        squad_count, nullptr, &ctx.scratch_resource);
    std::pmr::vector<task_manager_detail::GuardOrder> guards(squad_count, &ctx.scratch_resource);
    using task_manager_detail::AttackTier;
    {
        SANDBOX_PROFILE_PHASE("TaskManager/Assign scripted objectives");
        task_manager_detail::plan_squad_orders(squads,
                                               squad_orders_,
                                               objectives,
                                               guards,
                                               plan,
                                               AttackTier::Scripted,
                                               aggression_multipliers,
                                               relationships);
    }
    {
        SANDBOX_PROFILE_PHASE("TaskManager/Assign economic guards");
        std::pmr::vector<std::size_t> previous_cells{&ctx.scratch_resource};
        previous_cells.reserve(squad_count);
        for (auto const& previous : economic_guards_) {
            auto cell{previous.cell};
            if (previous.hauler.is_valid()) {
                auto const site{
                    std::ranges::find(guard_sites, previous.hauler, &EconomicGuardSite::hauler)};
                if (site != guard_sites.end()) {
                    cell = site->cell;
                }
            }
            previous_cells.push_back(cell);
        }
        task_manager_detail::plan_economic_guards(ctx,
                                                  influence_grid_,
                                                  squads,
                                                  targets,
                                                  plan,
                                                  guard_sites,
                                                  previous_cells,
                                                  guards,
                                                  economic_stats_);
    }
    {
        SANDBOX_PROFILE_PHASE("TaskManager/Assign shipments");
        task_manager_detail::plan_squad_orders(squads,
                                               squad_orders_,
                                               objectives,
                                               guards,
                                               plan,
                                               AttackTier::Shipment,
                                               aggression_multipliers,
                                               relationships);
    }
    {
        SANDBOX_PROFILE_PHASE("TaskManager/Assign ordinary targets");
        task_manager_detail::plan_squad_orders(squads,
                                               squad_orders_,
                                               objectives,
                                               guards,
                                               plan,
                                               AttackTier::Ordinary,
                                               aggression_multipliers,
                                               relationships);
    }
    auto const repairs{task_manager_detail::plan_repairs(ctx, targets)};
    std::pmr::vector<task_manager_detail::KillTarget*> selected(
        squad_count, nullptr, &ctx.scratch_resource);
    auto const fighter_locations{locations.const_view<EntityType::Fighter>()};
    {
        SANDBOX_PROFILE_PHASE("TaskManager/Plan regional defence");
        std::pmr::vector<std::size_t> spare_squads{&ctx.scratch_resource};
        for (std::size_t index{}; index < squad_count; ++index) {
            if (squads[index].count && !plan[index] && guards[index].cell == std::dynamic_extent) {
                spare_squads.push_back(index);
            }
        }
        plan_squad_defence(influence_grid_,
                           squads,
                           spare_squads,
                           fighter_locations,
                           squad_defence_cells_,
                           ctx.scratch_resource);
        for (auto const& site : guard_sites) {
            influence_grid_.add_guard_demand(site.cell, site.team, site.demand);
            influence_grid_.commit_force(site.cell, site.team, site.committed);
        }
    }

    {
        SANDBOX_PROFILE_PHASE("TaskManager/Select attack targets");
        for (std::size_t index{}; index < squad_count; ++index) {
            auto const* objective{plan[index]};
            if (auto* const threat{guards[index].threat}) {
                auto const team{squads[index].team};
                selected[index] = threat;
                threat->assigned[team] = true;
                threat->assigned_values[team] = std::max(
                    {threat->assigned_values[team], TaskValue{1}, threat->value_for(team)});
            } else if (objective) {
                auto const& squad{squads[index]};
                auto& target{
                    task_manager_detail::select_member(*objective, squad, fighter_locations)};
                target.assigned[squad.team] = true;
                target.assigned_values[squad.team] = objective->value(squad.team);
                selected[index] = &target;
            }
        }
    }

    // Publish the completed plan through individual fighter executors.
    {
        SANDBOX_PROFILE_PHASE("TaskManager/Publish kill tasks");
        player_kill_values_.fill(0);
        for (auto const team : EnumTraits<Team>::values) {
            auto& tasks{active_tasks_[team]};
            for (auto const task : tasks) {
                auto const id{instruction(first_instruction(task)).kill()};
                if (auto* const target{task_manager_detail::find_target(targets, id)}) {
                    target->tasks[team] = task;
                }
            }

            tasks.clear();
            for (auto& target : targets) {
                if (!relationships.hostile(team, target.owner)) {
                    continue;
                }
                auto const value{target.value_for(team)};
                if (target.id.entity_type() == EntityType::PlayerShip) {
                    player_kill_values_[team] = value;
                }

                auto& task{target.tasks[team]};
                if (!task.is_valid()) {
                    if (!target.assigned[team] && target.objective_values[team] == 0) {
                        continue;
                    }

                    task = add_task({Instruction::make_kill(target.id), jump_to_idle});
                }

                tasks.push_back(task);
                task_values_[task.index()] =
                    target.assigned[team] ? target.assigned_values[team] : value;
            }
        }
    }

    {
        SANDBOX_PROFILE_PHASE("TaskManager/Publish fighter orders");
        auto const executors{ctx.executors.view<EntityType::Fighter>()};
        for (std::size_t index{}; index < squad_count; ++index) {
            auto const& squad{squads[index]};
            squad_orders_[index] = plan[index] ? plan[index]->id : KillObjectiveId{};
            economic_guards_[index] = {guards[index].cell, guards[index].hauler};
            auto& flank{squad_flanks_[index]};
            auto const previous_flank_target{flank.target};
            auto task{selected[index] ? selected[index]->tasks[squad.team] : TaskId{0}};
            if (selected[index] && !guards[index].threat) {
                auto const target{selected[index]->id};
                task = attack_task(
                    flank, squad, target, locations.const_view(target.entity_type())[target], task);
            } else {
                flank.target = {};
                if (!selected[index] && guards[index].cell != std::dynamic_extent) {
                    task = defence_task(squad.team, guards[index].cell);
                } else if (!selected[index] && squad_defence_cells_[index] != std::dynamic_extent) {
                    task = defence_task(squad.team, squad_defence_cells_[index]);
                }
            }

            auto const instruction{first_instruction(task)};
            auto const flanking{flank.target.is_valid()};
            auto const new_flank{flanking && flank.target != previous_flank_target};
            for (auto const member : squad.live_members()) {
                auto const row{member.index()};
                auto const current{executors.current_instructions[row]};
                auto const on_attack{flanking && current.index() == instruction.index() + 1};
                if (new_flank || (current != instruction && !on_attack) ||
                    executors.pending_tasks[row].is_valid()) {
                    executors.pending_tasks[row] = task;
                }
            }
        }
    }

    {
        SANDBOX_PROFILE_PHASE("TaskManager/Publish repair orders");
        auto const repair_executors{ctx.executors.view<EntityType::RepairCraft>()};
        for (auto const& repair : repairs) {
            TaskId task{0};
            if (repair.capital.is_valid()) {
                auto const capital_index{repair.capital.index()};
                if (capital_repair_tasks_.size() <= capital_index) {
                    capital_repair_tasks_.resize(capital_index + 1);
                }
                auto& capital_task{capital_repair_tasks_[capital_index]};
                if (!capital_task.is_valid()) {
                    capital_task =
                        add_task({Instruction::make_repair(repair.capital), jump_to_idle});
                }
                task = capital_task;
            }

            auto const index{repair.craft.index()};
            if (repair_executors.current_instructions[index] != first_instruction(task) ||
                repair_executors.pending_tasks[index].is_valid()) {
                repair_executors.pending_tasks[index] = task;
            }
        }
    }
}
}
