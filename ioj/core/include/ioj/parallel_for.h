#pragma once

#include <ioj/require.h>

#include <oneapi/tbb/blocked_range.h>
#include <oneapi/tbb/parallel_for.h>
#include <oneapi/tbb/task_arena.h>

#include <algorithm>
#include <concepts>
#include <cstdint>

namespace ioj {
inline auto parallel_worker_count() noexcept -> std::uint32_t {
    // oneTBB can use slot 1 even when the arena concurrency is 1.
    return static_cast<std::uint32_t>(std::max(2, oneapi::tbb::this_task_arena::max_concurrency()));
}

// Resolve the slot inside each callback in the arena used for sizing.
inline auto current_worker_index() noexcept -> std::uint32_t {
    auto const index{oneapi::tbb::this_task_arena::current_thread_index()};
    require(index >= 0, "No active parallel worker slot");
    return static_cast<std::uint32_t>(index);
}

// Process disjoint [0, end) chunks and wait for every callback to finish.
template <std::integral Index, typename Function>
void parallel_for(Index const end, Function const& function) {
    oneapi::tbb::parallel_for(oneapi::tbb::blocked_range<Index>{0, end},
                              [&function](oneapi::tbb::blocked_range<Index> const& range) {
                                  function(range.begin(), range.end());
                              });
}
}
