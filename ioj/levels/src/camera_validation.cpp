#include "validation.h"

#include <cmath>
#include <cstdint>
#include <format>

namespace ioj::levels::detail {
void validate_camera(LevelCameraDefinition const& camera,
                     IdSet const& entity_ids,
                     Diagnostics& result) {
    if (camera.target_entity_ids.empty()) {
        result.add(DiagnosticCode::MissingCameraTarget,
                   "level.camera.target-entity-ids",
                   "Initial camera has no target entities");
    }
    IdSet targets;
    auto const target_count{camera.target_entity_ids.size()};
    for (std::uint32_t index{}; index < target_count; ++index) {
        auto const& id{camera.target_entity_ids[index]};
        if (!targets.insert(id).second) {
            result.add(
                DiagnosticCode::DuplicateCameraTarget,
                "level.camera.target-entity-ids",
                std::format("Initial camera target {} duplicates entity '{}'", index, id.value));
            continue;
        }
        if (id.empty() || !entity_ids.contains(id)) {
            result.add(DiagnosticCode::CameraTargetNotFound,
                       "level.camera.target-entity-ids",
                       std::format("Initial camera target '{}' is not declared", id.value));
        }
    }
    if (!std::isfinite(camera.distance) || camera.distance <= 0.0) {
        result.add(DiagnosticCode::InvalidCameraDistance,
                   "level.camera.distance",
                   "Initial camera distance must be finite and greater than zero");
    }
    auto const& direction{camera.offset_direction};
    auto const finite{is_finite(direction)};
    auto const nearly_zero{std::abs(direction.x()) <= 1.0e-4 && std::abs(direction.y()) <= 1.0e-4 &&
                           std::abs(direction.z()) <= 1.0e-4};
    if (!finite || nearly_zero) {
        result.add(DiagnosticCode::InvalidCameraOffsetDirection,
                   "level.camera.offset-direction",
                   "Initial camera offset direction must be finite and non-zero");
    }
}
}
