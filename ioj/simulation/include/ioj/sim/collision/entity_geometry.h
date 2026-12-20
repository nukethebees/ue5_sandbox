#pragma once

#include "ioj/enum_array.h"
#include "ioj/math_types.h"
#include "ioj/sim/entities/entity_type.h"
#include <ioj/world_aabb.h>

namespace ioj::sim::collision {
struct EntityAABBs {
    constexpr void set_centre(EntityType const type, Vector3f const centre) noexcept {
        centre_xs_[type] = centre.x();
        centre_ys_[type] = centre.y();
        centre_zs_[type] = centre.z();
    }

    constexpr void set_half_extents(EntityType const type, Vector3f const half_extents) noexcept {
        half_extent_xs_[type] = half_extents.x();
        half_extent_ys_[type] = half_extents.y();
        half_extent_zs_[type] = half_extents.z();
    }

    [[nodiscard]] constexpr auto centre(EntityType const type) const noexcept -> Vector3f {
        return Vector3f{centre_xs_[type], centre_ys_[type], centre_zs_[type]};
    }
    [[nodiscard]] constexpr auto half_extents(EntityType const type) const noexcept -> Vector3f {
        return Vector3f{half_extent_xs_[type], half_extent_ys_[type], half_extent_zs_[type]};
    }
  private:
    using Values = EnumArray<float, EntityType>;

    Values centre_xs_{};
    Values centre_ys_{};
    Values centre_zs_{};
    Values half_extent_xs_{};
    Values half_extent_ys_{};
    Values half_extent_zs_{};
};

[[nodiscard]] auto make_entity_world_bounds(EntityAABBs const& bounds,
                                            EntityType type,
                                            Vector3f position,
                                            Quaternion4f orientation) noexcept -> WorldAabb;
[[nodiscard]] auto get_entity_radius(EntityAABBs const& bounds, EntityType type) noexcept -> float;
} // namespace ioj::sim::collision
