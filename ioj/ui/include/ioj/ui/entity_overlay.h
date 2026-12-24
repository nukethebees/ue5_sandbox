#pragma once

#include "ioj/ui/types.h"

#include <cstddef>
#include <cstdint>
#include <optional>

namespace ioj::ui::entity_overlay {
struct Instance {
    Vector3f world_position{};
    float health{};
    float world_radius{};
    std::uint32_t display_data{};
};

[[nodiscard]] auto source_sizes_match(std::size_t position_count,
                                      std::size_t health_count,
                                      std::size_t radius_count) noexcept -> bool;
[[nodiscard]] auto pack_display_data(Color4f fill_color) noexcept -> std::uint32_t;

class Collector {
  public:
    void begin(Vector3f origin, float maximum_range) noexcept;
    [[nodiscard]] auto try_add(Vector3f position,
                               float normalized_health,
                               float world_radius,
                               std::uint32_t display_data) noexcept -> std::optional<Instance>;

    [[nodiscard]] auto invalid_health_count() const noexcept -> std::int32_t {
        return invalid_health_count_;
    }
  private:
    Vector3f origin_{};
    float maximum_range_squared_{};
    std::int32_t invalid_health_count_{};
};
}
