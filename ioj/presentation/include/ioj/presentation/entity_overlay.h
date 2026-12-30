#pragma once

#include <ioj/presentation/agent_display_batch.h>
#include <ioj/presentation/entity_overlay_collection_result.h>
#include <ioj/settings/entity_overlay.h>
#include <ioj/sim/entities/entity_type_radii.h>
#include <ioj/ui/entity_overlay.h>
#include <ioj/virtual_array.h>

#include <span>

namespace ioj::presentation {
struct EntityOverlayHealthMaximums;
struct EntityOverlayTeamColours;

auto sanitize_entity_overlay_settings(settings::EntityOverlay settings) -> settings::EntityOverlay;

auto collect_entity_overlay_instances(std::span<AgentDisplayBatch const> batches,
                                      sim::EntityTypeRadii const& entity_type_radii,
                                      EntityOverlayTeamColours const& team_colours,
                                      EntityOverlayHealthMaximums const& maximum_health,
                                      Vector3f origin,
                                      float maximum_range,
                                      VirtualArray<ui::entity_overlay::Instance>& output_instances)
    -> EntityOverlayCollectionResult;
}
