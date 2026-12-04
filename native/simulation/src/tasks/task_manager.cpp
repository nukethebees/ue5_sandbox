#include <ioj/sim/tasks/task_manager.h>

#include <ioj/enum_array.h>
#include <ioj/enum_traits.h>
#include <ioj/require.h>
#include <ioj/sim/entities/entity_identity_layout.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/expressions/condition_manager.h>
#include <ioj/sim/expressions/expr_handle.h>
#include <ioj/sim/levels/level_event_manager.h>
#include <ioj/sim/tasks/executor_table.h>
#include <ioj/sim/tasks/task_allocation_context.h>

#include <algorithm>
#include <cassert>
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
    , active_tasks_{make_enum_array<Team>(
          [&resource] { return std::pmr::vector<TaskId>{&resource}; })}
    , free_entities_{make_enum_array<Team, EntityType>(
          [&resource] { return std::pmr::vector<EntityId>{&resource}; })} {
    static_cast<void>(add_task({Instruction::make_idle(), jump_to_idle}));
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
auto TaskManager::add_task(std::initializer_list<Instruction> const instructions) -> TaskId {
    return add_task(std::span<Instruction const>{instructions.begin(), instructions.size()});
}

/* **************************************** */
// Entity registration
/* **************************************** */
void TaskManager::register_entities(Team const team, std::span<EntityId const> const ids) {
    for (auto const id : ids) {
        free_entities_[team, id.entity_type()].push_back(id);
    }
}
void TaskManager::finish_task(Team const team, EntityId const entity) {
    free_entities_[team, entity.entity_type()].push_back(entity);
}
void TaskManager::unregister_dead_fighters(EntityLedger const& ledger) {
    constexpr auto type{EntityType::Fighter};
    auto const offset{entity_identity_offsets[type]};
    auto const issued{ledger.issued_counts()[type]};
    auto const history{ledger.history()};
    auto const life_states{history.life_state().subspan(offset, issued)};

    for (auto const team : EnumTraits<Team>::values) {
        auto& free{free_entities_[team, type]};
        std::erase_if(free, [life_states](EntityId const id) {
            return life_states[id.index()] != LifeState::Alive;
        });
    }
}

/* **************************************** */
// Planning and allocation
/* **************************************** */
namespace task_manager_detail {
using TaskValue = TaskManager::TaskValue;

inline constexpr auto kill_points{[] {
    EnumArray<TaskValue, EntityType> points;
    points[EntityType::CapitalShip] = 8;
    points[EntityType::Turret] = 3;
    points[EntityType::PlayerShip] = 2;
    points[EntityType::Fighter] = 1;
    points[EntityType::TubeSpinner] = 0;
    return points;
}()};

struct KillTarget {
    auto value_for(Team const team, bool const has_objective) const -> TaskValue {
        auto const objective{objective_values[team]};
        if (objective < 0) {
            return objective;
        }

        auto const retaliation{retaliation_values[team]};
        if (objective > 0) {
            return objective + retaliation;
        }

        if (has_objective && retaliation == 0) {
            return 0;
        }

        return kill_points[id.entity_type()] + retaliation;
    }

    EntityId id;
    Team owner;
    TeamArray<TaskId> tasks{};
    TeamArray<TaskValue> objective_values{};
    TeamArray<TaskValue> retaliation_values{};
    TeamArray<std::uint32_t> committed{};
    TeamArray<std::uint32_t> new_assignments{};
};

auto discover_targets(EntityLedger const& ledger, std::pmr::memory_resource& scratch)
    -> std::pmr::vector<KillTarget> {
    std::pmr::vector<KillTarget> targets{&scratch};
    targets.reserve(static_cast<std::size_t>(ledger.count_alive()));
    auto const history{ledger.history()};
    auto const life_states{history.life_state()};
    auto const teams{history.teams()};
    auto const& issued{ledger.issued_counts()};

    // Type then ordinal is the packed EntityId order, also used to break allocation ties.
    for (auto const type : entity_type_damageable_values) {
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

void value_retaliation(EntityLedger const& ledger, std::span<KillTarget> const targets) {
    auto const teams{ledger.history().teams()};
    for (auto const kill : ledger.combat_kills()) {
        auto* const attacker{find_target(targets, kill.killer)};
        if (attacker == nullptr) {
            continue;
        }

        auto const victim_team{teams[ledger.history_index(kill.victim)]};
        if (attacker->owner != victim_team) {
            attacker->retaliation_values[victim_team] += kill_points[kill.victim.entity_type()];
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

auto value_objectives(TaskAllocationContext const ctx, std::span<KillTarget> const targets)
    -> TeamArray<bool> {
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

    TeamArray<bool> has_objective{};
    for (auto const& target : targets) {
        for (auto const team : EnumTraits<Team>::values) {
            if (target.owner != team && target.objective_values[team] > 0) {
                has_objective[team] = true;
            }
        }
    }

    return has_objective;
}

void count_committed_fighters(std::span<KillTarget> const targets,
                              ExecutorConstView const fighters,
                              TaskManager const& manager) {
    for (auto const& fighter : targets) {
        if (fighter.id.entity_type() != EntityType::Fighter) {
            continue;
        }

        auto const index{fighter.id.index()};
        auto const pending{fighters.pending_tasks[index]};
        auto const handle{pending.is_valid() ? manager.first_instruction(pending)
                                             : fighters.current_instructions[index]};
        auto const order{manager.instruction(handle)};
        if (order.kind() == InstructionKind::Kill) {
            if (auto* const target{find_target(targets, order.kill())}) {
                ++target->committed[fighter.owner];
            }
        }
    }
}

void plan_assignments(std::span<KillTarget> const targets,
                      Team const team,
                      bool const has_objective,
                      std::size_t const free_fighters) {
    for (std::size_t fighter{}; fighter < free_fighters; ++fighter) {
        KillTarget* best{};
        double best_priority{};
        for (auto& target : targets) {
            if (target.owner == team) {
                continue;
            }

            auto const value{target.value_for(team, has_objective)};
            auto const force{target.committed[team] + target.new_assignments[team]};
            auto const priority{static_cast<double>(value) / (force + 1)};
            if (priority > best_priority) {
                best = &target;
                best_priority = priority;
            }
        }

        if (best == nullptr) {
            break;
        }

        ++best->new_assignments[team];
    }
}
}

void TaskManager::allocate(TaskAllocationContext const ctx) {
    --allocation_countdown_;
    if (allocation_countdown_ != 0) {
        return;
    }

    allocation_countdown_ = allocation_period_ticks;
    auto const& ledger{ctx.level.entity_ledger()};
    auto targets{task_manager_detail::discover_targets(ledger, ctx.scratch_resource)};
    task_manager_detail::value_retaliation(ledger, targets);
    auto const has_objective{task_manager_detail::value_objectives(ctx, targets)};

    constexpr auto fighter_type{EntityType::Fighter};
    task_manager_detail::count_committed_fighters(
        targets, ctx.executors.const_view<fighter_type>(), *this);
    for (auto const team : EnumTraits<Team>::values) {
        task_manager_detail::plan_assignments(
            targets, team, has_objective[team], free_entities_[team, fighter_type].size());
    }

    // Publish the completed plan through the fighter executors.
    player_kill_values_.fill(0);
    auto const pending{ctx.executors.view<fighter_type>().pending_tasks};
    for (auto const team : EnumTraits<Team>::values) {
        auto& tasks{active_tasks_[team]};
        for (auto const task : tasks) {
            auto const id{instruction(first_instruction(task)).kill()};
            if (auto* const target{task_manager_detail::find_target(targets, id)}) {
                target->tasks[team] = task;
            }
        }

        tasks.clear();

        auto& free{free_entities_[team, fighter_type]};
        std::size_t assigned{};
        for (auto const& target : targets) {
            auto const value{target.value_for(team, has_objective[team])};
            if (target.id.entity_type() == EntityType::PlayerShip && target.owner != team) {
                player_kill_values_[team] = value;
            }

            auto const count{target.new_assignments[team]};
            auto task{target.tasks[team]};
            if (!task.is_valid()) {
                if (count == 0 && target.objective_values[team] == 0) {
                    continue;
                }

                task = add_task({Instruction::make_kill(target.id), jump_to_idle});
            }

            tasks.push_back(task);
            task_values_[task.index()] = value;
            for (std::uint32_t i{}; i < count; ++i) {
                pending[free[assigned++].index()] = task;
            }
        }

        if (assigned != 0) {
            assert(assigned == free.size());
            free.clear();
        }
    }
}
}
