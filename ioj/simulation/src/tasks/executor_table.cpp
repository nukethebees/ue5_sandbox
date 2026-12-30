#include <ioj/sim/tasks/executor_table.h>

#include <ioj/sim/tasks/task_manager.h>
#include <ioj/subspan.h>

#include <cassert>

namespace ioj::sim::tasks {
ExecutorTable::ExecutorTable(std::pmr::memory_resource& resource)
    : pending_tasks(entity_identity_capacity, &resource)
    , current_instructions(entity_identity_capacity, &resource) {}

auto ExecutorTable::subspan_for(EntityType const type) noexcept -> Subspan {
    return Subspan{entity_identity_offsets[type], entity_lifetime_capacities[type]};
}

void ExecutorTable::initialise_entities(EntityType const type,
                                        std::span<EntityId const> const ids) noexcept {
    auto const view{this->view(type)};
    for (auto const id : ids) {
        assert(id.is_valid() && id.entity_type() == type && id.index() < view.pending_tasks.size());
        auto const index{id.index()};
        view.pending_tasks[index] = TaskId{};
        view.current_instructions[index] = TaskManager::idle_instruction;
    }
}
}
