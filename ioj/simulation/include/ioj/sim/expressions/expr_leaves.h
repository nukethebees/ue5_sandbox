#pragma once

#include <ioj/enum_range_array.h>
#include <ioj/expr_kind.h>
#include <ioj/index_span.h>
#include <ioj/kill_count.h>
#include <ioj/sim/expressions/expr_result.h>
#include <ioj/sim/expressions/latch_handle.h>
#include <ioj/sim/expressions/leaf_data_handle.h>
#include <ioj/sim/expressions/leaf_index.h>
#include <ioj/sim/expressions/timer_handle.h>
#include <ioj/sim/levels/level_entity_ref.h>
#include <ioj/vector.h>

#include <array>
#include <cstddef>
#include <memory_resource>
#include <vector>

namespace ioj::sim {
struct ExprLeaves {
    using LeafRun = std::pmr::vector<LeafIndex>;

    explicit ExprLeaves(std::pmr::memory_resource& memory) noexcept
        : results{&memory}
        , data_handles{&memory}
        , leaves_by_kind{std::array{LeafRun{&memory},
                                    LeafRun{&memory},
                                    LeafRun{&memory},
                                    LeafRun{&memory},
                                    LeafRun{&memory},
                                    LeafRun{&memory}}}
        , destroyed_entities{&memory}
        , reached_entities{&memory}
        , positions{&memory}
        , radius_squared{&memory}
        , timers{&memory}
        , true_latches{&memory}
        , false_latches{&memory}
        , kill_sources{&memory}
        , kill_targets{&memory}
        , kill_entities{&memory} {}

    [[nodiscard]] auto num_leaves() const noexcept -> std::size_t { return results.size(); }

    // Shared
    std::pmr::vector<ExprResult> results;
    std::pmr::vector<LeafDataHandle> data_handles;
    EnumRangeArray<LeafRun, expr_kind_leaf_range> leaves_by_kind;

    // EntityDestroyed
    std::pmr::vector<LevelEntityRef> destroyed_entities;

    // EntityReachedPosition
    std::pmr::vector<LevelEntityRef> reached_entities;
    std::pmr::vector<Vector3f> positions;
    std::pmr::vector<double> radius_squared;

    // TimerElapsed
    std::pmr::vector<TimerHandle> timers;

    std::pmr::vector<LatchHandle> true_latches;
    std::pmr::vector<LatchHandle> false_latches;

    // EntityKillsReached
    std::pmr::vector<IndexSpan> kill_sources;
    std::pmr::vector<KillCount> kill_targets;
    std::pmr::vector<LevelEntityRef> kill_entities;
};
}
