#include "validation.h"
#include <ioj/require.h>

#include <cmath>
#include <cstdint>

namespace ioj::levels::detail {
void validate_camera(LevelCameraDefinition const& camera, IdSet const& entity_ids) {
    require(!camera.target_entity_ids.empty(), "Initial camera has no target entities");
    IdSet targets;
    auto const target_count{camera.target_entity_ids.size()};
    targets.reserve(target_count);
    for (std::uint32_t index{}; index < target_count; ++index) {
        auto const& id{camera.target_entity_ids[index]};
        require(!id.empty() && entity_ids.contains(id), "Unknown camera target");
        require(targets.insert(id), "Duplicate camera target");
    }
    require(std::isfinite(camera.distance) && camera.distance > 0.0,
            "Initial camera distance must be finite and greater than zero");
    auto const& direction{camera.offset_direction};
    auto const finite{is_finite(direction)};
    auto const nearly_zero{std::abs(direction.x()) <= 1.0e-4 && std::abs(direction.y()) <= 1.0e-4 &&
                           std::abs(direction.z()) <= 1.0e-4};
    require(finite && !nearly_zero, "Initial camera offset direction must be finite and non-zero");
}
}
