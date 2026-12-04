#pragma once

#include <ioj/sim/entities/entity_id.h>
#include <ioj/sim/entities/team_entity_array.h>
#include <ioj/sim/tasks/instruction.h>
#include <ioj/sim/tasks/instruction_handle.h>
#include <ioj/sim/tasks/task_id.h>
#include <ioj/team_array.h>

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <memory_resource>
#include <span>
#include <vector>

namespace ioj::sim {
class EntityLedger;
}

namespace ioj::sim::tasks {
struct TaskAllocationContext;

// Store task programs. Allocate them to entities.
class TaskManager {
  public:
    using AllocationCountdown = std::uint32_t;
    using TaskValue = std::int64_t;

    static constexpr InstructionHandle idle_instruction{0};
    static constexpr Instruction jump_to_idle{Instruction::make_jump(idle_instruction)};
    static constexpr AllocationCountdown allocation_period_ticks{60};
    static constexpr AllocationCountdown initial_allocation_countdown{1};

    /* **************************************** */
    // Lifecycle
    /* **************************************** */
    // Keep the resource alive until after this manager and its storage are destroyed.
    explicit TaskManager(std::pmr::memory_resource& resource = *std::pmr::new_delete_resource());

    /* **************************************** */
    // Task registration
    /* **************************************** */
    // Task instructions must end with jump_to_idle. Registration is independent of team activation.
    [[nodiscard]] auto add_task(std::span<Instruction const> instructions) -> TaskId;
    [[nodiscard]] auto add_task(std::initializer_list<Instruction> instructions) -> TaskId;

    /* **************************************** */
    // Entity registration
    /* **************************************** */
    void register_entities(Team team, std::span<EntityId const> ids);
    void finish_task(Team team, EntityId entity);
    // Publish the whole death batch to the ledger before pruning the free lists.
    void unregister_dead_fighters(EntityLedger const& ledger);

    /* **************************************** */
    // Accessors
    /* **************************************** */
    [[nodiscard]] auto instruction(InstructionHandle const handle) const -> Instruction {
        assert(handle.index() < instructions_.size());
        return instructions_[handle.index()];
    }
    [[nodiscard]] auto first_instruction(TaskId const task) const -> InstructionHandle {
        assert(task.index() < task_entries_.size());
        return task_entries_[task.index()];
    }
    [[nodiscard]] auto task_value(TaskId const task) const -> TaskValue {
        assert(task.index() < task_values_.size());
        return task_values_[task.index()];
    }
    [[nodiscard]] auto player_kill_values() const -> TeamArray<TaskValue> const& {
        return player_kill_values_;
    }

    /* **************************************** */
    // Planning and allocation
    /* **************************************** */
    // Call once per simulation tick
    void allocate(TaskAllocationContext ctx);

  private:
    std::pmr::vector<Instruction> instructions_;

    std::pmr::vector<InstructionHandle> task_entries_;
    std::pmr::vector<TaskValue> task_values_;
    TeamArray<TaskValue> player_kill_values_{};

    AllocationCountdown allocation_countdown_{initial_allocation_countdown};
    TeamArray<std::pmr::vector<TaskId>> active_tasks_;
    TeamEntityArray<std::pmr::vector<EntityId>> free_entities_;
};
}
