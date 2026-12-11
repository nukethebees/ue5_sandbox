#pragma once

#include "player/diagnostics_lattice.h"
#include <ioj/settings/presentation_styles.h>
#include <ioj/vector.h>

#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

namespace ioj::sim::tasks {
class InfluenceGrid;
}

namespace ioj {
class DiagnosticsInfluence {
  public:
    static constexpr auto invalid_revision{std::numeric_limits<std::uint64_t>::max()};

    void draw(sim::tasks::InfluenceGrid const& grid,
              settings::TeamColours const& colours,
              Vector3d focus_position_cm,
              Vector3d view_size_km,
              int default_slice_count);
    void reset_cache() {
        revision_ = invalid_revision;
        slice_offset_ = 0;
        slice_count_ = 0;
        ++plot_epoch_;
    }

  private:
    void rebuild(sim::tasks::InfluenceGrid const& grid);

    int team_{};
    int field_{};
    int projection_{};
    int slice_{};
    int slice_offset_{};
    int slice_count_{};
    float threshold_{};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-bool-member"
#endif
    bool auto_range_{true};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
    float colour_range_[2]{0.f, 1.f};
    std::uint64_t revision_{invalid_revision};
    std::uint32_t plot_epoch_{};
    Vector<std::int32_t, 3> first_cell_{};
    Vector<std::int32_t, 3> end_cell_{};
    std::vector<float> plane_;
    settings::TeamColours colours_{};
    std::vector<std::uint32_t> plane_colours_;
    DiagnosticsLattice lattice_;
    std::vector<DiagnosticsLatticeEdge> edges_;
    std::vector<std::size_t> layer_offsets_;
    std::vector<int> sampled_layers_;
};
}
