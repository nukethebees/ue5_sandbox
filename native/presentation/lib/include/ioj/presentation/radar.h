#pragma once

#include <ioj/presentation/agent_display_batch.h>
#include <ioj/settings/radar.h>
#include <ioj/transform3d.h>
#include <ioj/ui/radar.h>
#include <ioj/vector.h>

#include <cstdint>
#include <span>

namespace ioj::presentation {
auto sanitize_radar_settings(settings::Radar settings) -> settings::Radar;

struct RadarContactColours {
    std::uint32_t friendly{ui::radar::pack_color({0.12f, 0.72f, 1.0f, 1.0f})};
    std::uint32_t hostile{ui::radar::pack_color({1.0f, 0.08f, 0.035f, 1.0f})};
    std::uint32_t neutral{ui::radar::pack_color({0.78f, 0.84f, 0.86f, 1.0f})};
};

struct RadarCollectionResult {
    std::int32_t candidate_count{};
    std::int32_t visible_count{};
};

// The player marker is emitted last.
auto collect_radar_instances(std::span<AgentDisplayBatch const> batches,
                             RadarContactColours const& contact_colours,
                             Transform3d const& player_transform,
                             sim::EntityId player_id,
                             Team player_team,
                             settings::Radar const& settings,
                             ui::radar::Frame& output_frame) -> RadarCollectionResult;

namespace radar {
auto curve_parameter(settings::Radar const& settings) -> float;
auto map_distance(float normalized_distance, float curve) -> float;
auto to_radar_display_radius(float world_distance, settings::Radar const& settings) -> float;
auto to_radar_position(Vector3f local_delta, settings::Radar const& settings, float curve)
    -> Vector3f;
auto to_radar_position(Vector3f local_delta, settings::Radar const& settings) -> Vector3f;
}
}
