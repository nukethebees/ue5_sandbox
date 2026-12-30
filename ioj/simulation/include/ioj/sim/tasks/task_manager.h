#pragma once

#include <ioj/sim/entities/entity_id.h>
#include <ioj/sim/entities/team_entity_array.h>
#include <ioj/sim/expressions/expr_handle.h>
#include <ioj/sim/tasks/instruction.h>
#include <ioj/sim/tasks/instruction_handle.h>
#include <ioj/sim/tasks/task_id.h>
#include <ioj/team_array.h>
#include <ioj/virtual_array.h>

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <span>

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
    TaskManager() noexcept;

    /* **************************************** */
    // Task registration
    /* **************************************** */
    // Task instructions must end with jump_to_idle. Registration is independent of team activation.
    [[nodiscard]] auto add_task(std::span<Instruction const> instructions) noexcept -> TaskId;
    [[nodiscard]] auto add_task(std::initializer_list<Instruction> instructions) noexcept -> TaskId;

    /* **************************************** */
    // Entity registration
    /* **************************************** */
    void register_entities(Team team, std::span<EntityId const> ids) noexcept;
    void finish_task(Team team, EntityId entity) noexcept;
    // Publish the whole death batch to the ledger before pruning the free lists.
    void unregister_dead_fighters(EntityLedger const& ledger) noexcept;

    /* **************************************** */
    // Accessors
    /* **************************************** */
    [[nodiscard]] auto instruction(InstructionHandle const handle) const noexcept -> Instruction {
        assert(handle.index() < instructions_.size());
        return instructions_[handle.index()];
    }
    [[nodiscard]] auto first_instruction(TaskId const task) const noexcept -> InstructionHandle {
        assert(task.index() < task_entries_.size());
        return task_entries_[task.index()];
    }
    [[nodiscard]] auto task_value(TaskId const task) const noexcept -> TaskValue {
        assert(task.index() < task_values_.size());
        return task_values_[task.index()];
    }

    /* **************************************** */
    // Planning and allocation
    /* **************************************** */
    // Call once per simulation tick
    void allocate(TaskAllocationContext ctx);

  private:
    VirtualArray<Instruction> instructions_;

    VirtualArray<InstructionHandle> task_entries_;
    VirtualArray<TaskValue> task_values_;

    AllocationCountdown allocation_countdown_{initial_allocation_countdown};
    TeamArray<VirtualArray<TaskId>> active_tasks_;
    TeamEntityArray<VirtualArray<EntityId>> free_entities_;

    std::size_t next_trigger_definition_{};
};
}
