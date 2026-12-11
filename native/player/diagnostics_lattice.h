#pragma once

#include <ioj/vector.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace ioj {
struct DiagnosticsLatticeEdge {
    Vector2f start_km;
    Vector2f end_km;
    float value{};
    std::uint32_t team_colour{};
};

class DiagnosticsLattice {
  public:
    void draw(std::span<DiagnosticsLatticeEdge const> edges,
              std::span<std::size_t const> layer_offsets,
              std::span<int const> sampled_layers,
              Vector3d view_low_km,
              Vector3d view_high_km,
              Vector3d grid_low_km,
              Vector3d grid_high_km,
              std::array<int, 3> dimensions,
              float threshold,
              float minimum,
              float maximum,
              int colormap);

  private:
    float yaw_degrees_{30.f};
    float pitch_degrees_{22.f};
    float zoom_{1.f};
    float separation_{1.f};
};
}
