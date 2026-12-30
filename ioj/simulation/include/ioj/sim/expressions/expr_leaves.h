#pragma once

#include <ioj/constrained_numbers.h>
#include <ioj/enum_range_array.h>
#include <ioj/expr_kind.h>
#include <ioj/sim/expressions/expression_tables.h>
#include <ioj/sim/expressions/latch_handle.h>
#include <ioj/sim/expressions/leaf_index.h>
#include <ioj/sim/expressions/timer_handle.h>
#include <ioj/sim/levels/level_entity_ref.h>
#include <ioj/virtual_array.h>

#include <cstdint>
#include <limits>

namespace ioj::sim {
struct ExprLeaves {
    using LeafRun = VirtualArray<LeafIndex>;

    [[nodiscard]] auto num_leaves() const noexcept -> std::uint32_t { return rows.size(); }

    // Shared
    ExpressionLeaves rows;
    EnumRangeArray<LeafRun, expr_kind_leaf_range> leaves_by_kind;

    // EntityDestroyed
    VirtualArray<LevelEntityRef> destroyed_entities;

    // EntityReachedPosition
    ReachedPositionConditions reached;

    // TimerElapsed
    VirtualArray<TimerHandle> timers;

    VirtualArray<LatchHandle> true_latches;
    VirtualArray<LatchHandle> false_latches;

    // EntityKillsReached
    KillConditions kills;
    VirtualArray<LevelEntityRef> kill_entities{
        Positive<std::uint32_t>::make(std::numeric_limits<std::uint32_t>::max())};
};
}
