#pragma once

#include <ioj/levels/control_context.h>
#include <ioj/presentation/entity_overlay.h>
#include <ioj/presentation/entity_overlay_health_maximums.h>
#include <ioj/presentation/entity_overlay_team_colours.h>
#include <ioj/presentation/level_frame.h>
#include <ioj/presentation/soft_target.h>
#include <ioj/settings/entity_overlay.h>
#include <ioj/sim/entities/entity_type_radii.h>
#include <ioj/ui/types.h>
#include <SpaceGamePresentation/entities/TeamColours.h>
#include <SpaceGamePresentation/presentation/WorldSoftTargetMaterialData.h>
#include <SpaceGameRendering/EntityOverlay/EntityOverlayFrameStore.h>
#include <SpaceGameRendering/EntityOverlay/EntityOverlayTypes.h>

#include <CoreMinimal.h>
#include <HAL/Platform.h>

struct FLevelVisualConfig;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UStaticMesh;

class FCanvas;
class UTextureRenderTarget2D;
namespace ioj {
struct SPACEGAMEPRESENTATION_API FEntityOverlayPresentation {
    void initialise(sim::EntityTypeRadii const& radii,
                    FLevelVisualConfig const& level_config,
                    UInstancedStaticMeshComponent* instances,
                    levels::ControlContext context);
    void update(UInstancedStaticMeshComponent* instances,
                presentation::LevelFrame const& frame,
                float delta_seconds);
    void draw(FCanvas& canvas, TObjectPtr<UTextureRenderTarget2D>& output) const;
  private:
    using FWorldSoftTargetCustomDataBuffer =
        TArray<float, TInlineAllocator<soft_target_world::custom_data_count * 2>>;
    void configure_world_soft_target_renderer(UInstancedStaticMeshComponent* instances,
                                              UStaticMesh* mesh,
                                              UMaterialInterface* material);
    void add_world_soft_target(UInstancedStaticMeshComponent* instances,
                               presentation::SoftTargetMarker const& marker,
                               FVector camera_location,
                               FVector camera_up,
                               FWorldSoftTargetCustomDataBuffer& custom_data);
    levels::ControlContext context_{levels::ControlContext::None};
    FEntityOverlayFrameStorePtr store_;
    FEntityOverlayView view_;
    presentation::SoftTargetState targets_;
    sim::EntityTypeRadii entity_radii_{};
    ioj::settings::EntityOverlay entity_overlay_settings_;
    FEntityOverlayStyle entity_overlay_style_;
    presentation::EntityOverlayTeamColours entity_overlay_team_colours_;
    presentation::EntityOverlayHealthMaximums entity_overlay_maximum_health_;
    float soft_target_mesh_vertical_radius_{};
    ui::Color4f soft_target_neutral_colour_{};
    ui::Color4f soft_target_in_range_colour_{};
};
}
