#pragma once

#include <ioj/presentation/entity_overlay.h>
#include <ioj/presentation/entity_overlay_health_maximums.h>
#include <ioj/presentation/entity_overlay_team_colours.h>
#include <ioj/presentation/hud_model.h>
#include <ioj/presentation/soft_target.h>
#include <ioj/settings/entity_overlay.h>
#include <ioj/settings/presentation_styles.h>
#include <ioj/sim/entities/entity_type_radii.h>
#include <ioj/ui/types.h>
#include <SpaceGamePresentation/entities/TeamColours.h>
#include <SpaceGamePresentation/presentation/WorldSoftTargetMaterialData.h>

#include <SandboxUI/EntityOverlay/EntityOverlayFrameStore.h>
#include <SandboxUI/EntityOverlay/EntityOverlayTypes.h>

#include <CoreMinimal.h>
#include <HAL/Platform.h>
#include <UObject/WeakObjectPtrTemplates.h>

struct FLevelVisualConfig;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UStaticMesh;

namespace ioj {
class USimulationHudWidget;
class UShipHudWidget;

struct SPACEGAMEPRESENTATION_API FHUDManager {
    void configure(sim::HudSettings settings) { model_.configure(settings); }

    void initialise(std::span<presentation::AgentDisplayBatch const> batches,
                    sim::EntityCounts const& entity_counts,
                    std::optional<presentation::PlayerFrame> const& player,
                    sim::EntityTypeRadii const& radii,
                    FLevelVisualConfig const& level_config,
                    UInstancedStaticMeshComponent* soft_target_instances);
    void deactivate();
    void advance(double dt,
                 std::span<presentation::AgentDisplayBatch const> batches,
                 sim::EntityCounts const& entity_counts,
                 std::optional<presentation::PlayerFrame> const& player);

    void register_hud(USimulationHudWidget& hud);
    void unregister_hud(USimulationHudWidget& hud);

    auto get_registered_hud_count() const noexcept -> int32 { return registered_huds_.Num(); }

  private:
    using FWorldSoftTargetCustomDataBuffer =
        TArray<float, TInlineAllocator<soft_target_world::custom_data_count * 2>>;

    struct FRegisteredHud {
        TWeakObjectPtr<USimulationHudWidget> hud;
        FEntityOverlayFrameStorePtr entity_overlay_frame_store;
        presentation::SoftTargetState soft_targets{};
    };

    void update_entity_overlays(std::span<presentation::AgentDisplayBatch const> batches,
                                std::optional<presentation::PlayerFrame> const& player,
                                float delta_seconds);
    void configure_world_soft_target_renderer(UStaticMesh* mesh, UMaterialInterface* material);
    void clear_world_soft_targets();
    void update_world_soft_targets(std::span<presentation::AgentDisplayBatch const> batches,
                                   presentation::PlayerFrame const& player,
                                   FEntityOverlayView const& view,
                                   FRegisteredHud& registration,
                                   float delta_seconds);
    void add_world_soft_target(presentation::SoftTargetMarker const& marker,
                               FVector camera_location,
                               FVector camera_up,
                               FLinearColor neutral_colour,
                               FLinearColor in_range_colour,
                               FWorldSoftTargetCustomDataBuffer& custom_data);
    void update_huds(presentation::HudChanges const& changes);
    void synchronise_hud(USimulationHudWidget& hud) const;
    void update_entity_count_hud(USimulationHudWidget& hud) const;
    void update_crosshair(UShipHudWidget& hud, Transform3d const& aim_socket) const;

    presentation::HudModel model_;
    TArray<FRegisteredHud> registered_huds_;
    sim::EntityTypeRadii entity_radii_{};
    bool sample_on_next_frame_{};
    ioj::settings::EntityOverlay entity_overlay_settings_;
    FEntityOverlayStyle entity_overlay_style_;
    presentation::EntityOverlayTeamColours entity_overlay_team_colours_;
    presentation::EntityOverlayHealthMaximums entity_overlay_maximum_health_;
    TWeakObjectPtr<UInstancedStaticMeshComponent> soft_target_instances_;
    float soft_target_mesh_vertical_radius_{};
    FTeamColours team_colours_;
    settings::AimingCursor aiming_cursor_;
};

}
