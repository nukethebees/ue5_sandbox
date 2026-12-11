#pragma once

#include "ioj/enum_array.h"
#include "ioj/math_types.h"
#include "ioj/settings/geometry_shapes.h"
#include "ioj/sim/entities/entity_type.h"
#include "ioj/sim/infrastructure/power_node_mode.h"
#include "ioj/sim/infrastructure/resource_building_mode.h"

#include <cstddef>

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

    constexpr void set_relay_bounds(settings::MeshBounds const bounds) noexcept {
        relay_bounds_ = bounds;
    }

    constexpr void set_producer_bounds(settings::MeshBounds const bounds) noexcept {
        producer_bounds_ = bounds;
    }

    [[nodiscard]] constexpr auto mesh_bounds(
        EntityType const type,
        PowerNodeMode const mode = PowerNodeMode::Generator,
        ResourceBuildingMode const building = ResourceBuildingMode::Consumer) const noexcept
        -> settings::MeshBounds {
        if (type == EntityType::PowerNode && mode == PowerNodeMode::Relay) {
            return relay_bounds_;
        }
        if (type == EntityType::ResourceBuilding && building == ResourceBuildingMode::Producer) {
            return producer_bounds_;
        }
        return {centre(type), half_extents(type)};
    }
  private:
    using Values = EnumArray<float, EntityType>;

    Values centre_xs_{};
    Values centre_ys_{};
    Values centre_zs_{};
    Values half_extent_xs_{};
    Values half_extent_ys_{};
    Values half_extent_zs_{};
    settings::MeshBounds relay_bounds_{};
    settings::MeshBounds producer_bounds_{};
};
} // namespace ioj::sim::collision
