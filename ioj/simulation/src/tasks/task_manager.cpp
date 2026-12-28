#include <ioj/sim/tasks/task_manager.h>

#include <ioj/enum_array.h>
#include <ioj/enum_traits.h>
#include <ioj/linear_set.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/entities/entity_life_state.h>
#include <ioj/sim/expressions/condition_manager.h>
#include <ioj/sim/levels/event_handle.h>
#include <ioj/sim/levels/level_event_manager.h>
#include <ioj/sim/levels/run_outcome.h>
#include <ioj/sim/tasks/executor_table.h>
#include <ioj/sim/tasks/task_allocation_context.h>

#include <sandbox/profiling/scope.h>

#include <algorithm>
#include <cassert>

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
    assert(!instructions.empty() && instructions.back() == jump_to_idle);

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
    auto const life_states{ledger.history(type).life_state()};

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
void collect_live_targets(ExprHandle const condition,
                          TaskAllocationContext const ctx,
                          std::pmr::vector<ExprHandle>& pending_exprs,
                          LinearSet<ExprHandle>& visited_exprs,
                          std::pmr::vector<EntityId>& targets) {
    pending_exprs.clear();
    visited_exprs.clear();
    targets.clear();
    pending_exprs.push_back(condition);

    while (!pending_exprs.empty()) {
        auto const expression{pending_exprs.back()};
        pending_exprs.pop_back();
        if (!visited_exprs.insert(expression)) {
            continue;
        }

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
                if (!target.is_valid()) {
                    break;
                }

                if (ctx.ledger.life_state(target) != LifeState::Alive) {
                    break;
                }

                if (!std::ranges::contains(targets, target)) {
                    targets.push_back(target);
                }
                break;
            }
            default:
                break;
        }
    }
}
}

void TaskManager::allocate(TaskAllocationContext const ctx) {
    --allocation_countdown_;
    if (allocation_countdown_ != 0) {
        return;
    }

    SANDBOX_PROFILE_SCOPE("TaskManager::allocate");
    allocation_countdown_ = allocation_period_ticks;

    auto* const scratch{&ctx.scratch_resource};

    // Sum team contributions by condition.
    struct RootTaskValues {
        ExprHandle condition;
        TeamArray<TaskValue> task_values{};
    };

    std::pmr::vector<RootTaskValues> roots{scratch};
    auto const add_value{
        [&roots](ExprHandle const condition, Team const team, TaskValue const value) {
            if (value == 0) {
                return;
            }

            auto const root{std::ranges::find(roots, condition, &RootTaskValues::condition)};
            if (root == roots.end()) {
                roots.emplace_back(condition).task_values[team] = value;
            } else {
                root->task_values[team] += value;
            }
        }};

    {
        SANDBOX_PROFILE_SCOPE("Trigger contributions");
        auto const active_triggers{ctx.events.active_triggers()};
        auto const triggers{ctx.events.triggers()};
        auto const trigger_events{ctx.events.trigger_events()};
        auto const first_new{std::ranges::lower_bound(active_triggers, next_trigger_definition_)};
        auto const active_end{active_triggers.end()};
        for (auto current{first_new}; current != active_end; ++current) {
            auto const index{*current};
            auto const trigger{triggers[index]};
            std::size_t const begin{trigger.events.offset};
            auto const end{begin + trigger.events.count};
            for (auto event_index{begin}; event_index < end; ++event_index) {
                auto const event{trigger_events[event_index]};
                switch (event.kind()) {
                    case EventKind::ChangePoints: {
                        auto const change{ctx.events.change_points_event(event)};
                        add_value(trigger.condition, change.team, change.delta);
                        continue;
                    }
                    case EventKind::StopRun:
                        break;
                    default:
                        continue;
                }

                auto const outcome{event.stop_run()};
                if (outcome.kind() == RunOutcomeKind::Won) {
                    constexpr TaskValue win_value{1000};
                    add_value(trigger.condition, outcome.won(), win_value);
                }

                break;
            }
        }

        next_trigger_definition_ = triggers.size();
    }

    // Merge contributions by team and target.
    std::pmr::vector<ExprHandle> pending_exprs{scratch};
    LinearSet<ExprHandle> visited_exprs{scratch};
    std::pmr::vector<EntityId> targets{scratch};
    {
        SANDBOX_PROFILE_SCOPE("Discover and merge targets");
        if (!roots.empty()) {
            constexpr std::size_t initial_capacity{8};
            pending_exprs.reserve(initial_capacity);
            // A shared expression can be revisited after all expressions have been seen.
            visited_exprs.reserve(ctx.conditions.num_expressions() + 1);
            targets.reserve(initial_capacity);
        }

        for (auto const& root : roots) {
            task_manager_detail::collect_live_targets(
                root.condition, ctx, pending_exprs, visited_exprs, targets);
            // Apply each team's nonzero contribution once per target.
            for (auto const target : targets) {
                for (auto const team : EnumTraits<Team>::values) {
                    auto const contribution{root.task_values[team]};
                    if (contribution == 0) {
                        continue;
                    }

                    auto& team_tasks{active_tasks_[team]};
                    TaskId matching_task{};
                    for (auto const candidate_task : team_tasks) {
                        if (instruction(first_instruction(candidate_task)).kill() == target) {
                            matching_task = candidate_task;
                            break;
                        }
                    }

                    if (!matching_task.is_valid()) {
                        matching_task = add_task({Instruction::make_kill(target), jump_to_idle});
                        team_tasks.push_back(matching_task);
                    }

                    task_values_[matching_task.index()] += contribution;
                }
            }
        }
    }

    {
        SANDBOX_PROFILE_SCOPE("Retire and assign tasks");
        // Assign free entities by team.
        for (auto const team : EnumTraits<Team>::values) {
            auto& team_tasks{active_tasks_[team]};

            // Retire tasks whose targets died since discovery.
            std::erase_if(team_tasks, [&](TaskId const task) {
                auto const target{instruction(first_instruction(task)).kill()};
                return ctx.ledger.life_state(target) != LifeState::Alive;
            });

            if (team_tasks.empty()) {
                continue;
            }

            // Assign each entity type independently in round-robin order.
            for (auto const entity_type : EnumTraits<EntityType>::values) {
                auto& free_entities{free_entities_[team, entity_type]};
                if (free_entities.empty()) {
                    continue;
                }

                auto const pending_tasks{ctx.executors.view(entity_type).pending_tasks};

                auto const free_entity_count{free_entities.size()};
                std::size_t entities_assigned{};
                while (entities_assigned < free_entity_count) {
                    auto const entities_assigned_before_lap{entities_assigned};
                    for (auto const task : team_tasks) {
                        if (task_value(task) <= 0) {
                            continue;
                        }

                        auto const entity{free_entities[entities_assigned]};
                        pending_tasks[entity.index()] = task;
                        ++entities_assigned;
                        if (entities_assigned == free_entity_count) {
                            break;
                        }
                    }

                    if (entities_assigned == entities_assigned_before_lap) {
                        break;
                    }
                }

                if (entities_assigned == free_entity_count) {
                    free_entities.clear();
                }
            }
        }
    }
}
}
