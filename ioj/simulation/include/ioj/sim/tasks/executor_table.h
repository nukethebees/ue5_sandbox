#pragma once

#include <ioj/sim/entities/entity_identity_layout.h>
#include <ioj/sim/entities/entity_table_operations.h>
#include <ioj/sim/tasks/entity_executors.h>
#include <ioj/sim/tasks/instruction_handle.h>
#include <ioj/sim/tasks/task_id.h>
#include <ioj/subspan.h>

#include <cstddef>
#include <span>
#include <utility>

namespace ioj::sim::tasks {
struct ExecutorConstView {
    EntityType entity_type{};
    std::span<TaskId const> pending_tasks;
    std::span<InstructionHandle const> current_instructions;
};

struct ExecutorView {
    EntityType entity_type{};
    std::span<TaskId> pending_tasks;
    std::span<InstructionHandle> current_instructions;
};

// Store per-entity task execution state.
struct ExecutorTable : EntityTableOperations {
    using view_type = ExecutorView;
    using const_view_type = ExecutorConstView;

    ExecutorTable() noexcept;

    void initialise_entities(EntityType type, std::span<EntityId const> ids) noexcept;

    template <EntityType Type>
    void initialise_entities(std::span<EntityId const> const ids) noexcept {
        initialise_entities(Type, ids);
    }

  private:
    friend ioj::sim::EntityTableOperations;

    template <typename Self, typename Func>
    decltype(auto) with_columns(this Self& self, EntityType const type, Func&& func) noexcept(
        noexcept(std::forward<Func>(func)(std::span{self.columns_.pending_tasks(), Subspan{}.count},
                                          std::span{self.columns_.current_instructions(),
                                                    Subspan{}.count}))) {
        auto const subspan{subspan_for(type)};
        return std::forward<Func>(func)(
            std::span{self.columns_.pending_tasks() + subspan.offset, subspan.count},
            std::span{self.columns_.current_instructions() + subspan.offset, subspan.count});
    }

    [[nodiscard]] static constexpr auto is_supported_type(EntityType const type) noexcept -> bool {
        return static_cast<std::size_t>(type) < EntityTypeSizes::size();
    }

    [[nodiscard]] static auto subspan_for(EntityType type) noexcept -> Subspan;

    // Keep lifetime slots allocated; index each type's view with EntityId::index().
    EntityExecutors columns_;
};
}
