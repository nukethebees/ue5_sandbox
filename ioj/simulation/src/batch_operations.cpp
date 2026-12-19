#include <ioj/column_math.h>
#include <ioj/sim/entities/entity_access.h>
#include <ioj/sim/entities/entity_runs.h>
#include <ioj/sim/entities/entity_tables.h>

#include <cassert>
#include <cstdint>
#include <span>

namespace ioj::sim {
namespace {
void gather_run(EntityTables const& tables,
                EntityTypeRun const& run,
                vectors3f::View output,
                vectors3f::View speeds,
                std::span<std::uint8_t> found) {
    auto const positions{tables.locations(run.type)};
    auto const velocities{is_moving(run.type) && !speeds.is_empty()
                              ? tables.motion(run.type).velocities()
                              : vectors3f::ConstView{}};
    auto const rows{tables.rows(run.type)};
    auto const end{static_cast<std::uint32_t>(run.ids.size())};
    for (std::uint32_t i{}; i < end; ++i) {
        auto const index{run.ids[i].index()};
        auto const dest{run.caller_index(i)};
        auto const source{index < rows.size() ? rows[index] : EntityTables::missing_row};
        auto const present{source != EntityTables::missing_row};
        output.set(dest, present ? positions[source] : Vector3f{});
        if (!speeds.is_empty()) {
            speeds.set(dest, present && !velocities.is_empty() ? velocities[source] : Vector3f{});
        }
        if (!found.empty()) {
            found[dest] = present;
        }
    }
}
}

void gather_motion(EntityTables const& tables,
                   EntityRuns const& batch,
                   vectors3f::View positions,
                   vectors3f::View velocities,
                   std::span<std::uint8_t> found) {
    auto const count{positions.num()};
    assert(count == batch.ids.size() && (velocities.is_empty() || velocities.num() == count));
    assert(found.empty() || found.size() == count);

    std::uint32_t processed{};
    for (auto const& run : batch.populated()) {
        gather_run(tables, run, positions, velocities, found);
        processed += static_cast<std::uint32_t>(run.ids.size());
    }

    for (auto i{processed}; i < count; ++i) {
        auto const dest{batch.output_row(i)};
        positions.set(dest, Vector3f{});
        if (!velocities.is_empty()) {
            velocities.set(dest, Vector3f{});
        }
        if (!found.empty()) {
            found[dest] = false;
        }
    }
}
}
