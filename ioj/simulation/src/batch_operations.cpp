#include <ioj/math_types.h>
#include <ioj/sim/entities/entity_access.h>
#include <ioj/sim/entities/entity_runs.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/vector_projections.h>
#include <ioj/vector_views.h>

#include <cassert>
#include <cstdint>
#include <span>

namespace ioj::sim {
namespace {
void gather_run(EntityTables const& tables,
                EntityTypeRun const& run,
                Vec3fView<false> output,
                Vec3fView<false> speeds,
                std::span<std::uint8_t> found) noexcept {
    auto const positions{tables.locations(run.type)};
    auto const velocities{is_moving(run.type) && speeds.size() != 0
                              ? sim::velocities(tables.motion(run.type))
                              : Vec3fView<true>{}};
    auto const rows{tables.rows(run.type)};
    auto const end{static_cast<std::uint32_t>(run.ids.size())};
    for (std::uint32_t i{}; i < end; ++i) {
        auto const index{run.ids[i].index()};
        auto const dest{run.caller_index(i)};
        auto const source{index < rows.size() ? rows[index] : EntityTables::missing_row};
        auto const present{source != EntityTables::missing_row};
        output.set(dest, present ? positions[source] : Vector3f{});
        if (speeds.size() != 0) {
            speeds.set(dest, present && velocities.size() != 0 ? velocities[source] : Vector3f{});
        }
        if (!found.empty()) {
            found[dest] = present;
        }
    }
}
}

void gather_motion(EntityTables const& tables,
                   EntityRuns const& batch,
                   Vec3fView<false> positions,
                   Vec3fView<false> velocities,
                   std::span<std::uint8_t> found) noexcept {
    auto const count{positions.size()};
    assert(count == batch.ids.size() && (velocities.size() == 0 || velocities.size() == count));
    assert(found.empty() || found.size() == count);

    std::uint32_t processed{};
    for (auto const& run : batch.populated()) {
        gather_run(tables, run, positions, velocities, found);
        processed += static_cast<std::uint32_t>(run.ids.size());
    }

    for (auto i{processed}; i < count; ++i) {
        auto const dest{batch.output_row(i)};
        positions.set(dest, Vector3f{});
        if (velocities.size() != 0) {
            velocities.set(dest, Vector3f{});
        }
        if (!found.empty()) {
            found[dest] = false;
        }
    }
}
}
