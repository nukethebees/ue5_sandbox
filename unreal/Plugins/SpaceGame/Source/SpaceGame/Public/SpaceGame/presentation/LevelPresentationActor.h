#pragma once

#include <ioj/levels/presentation_mode.h>
#include <ioj/presentation/level_frame.h>
#include <ioj/presentation/level_init.h>
#include <ioj/settings/presentation_styles.h>
#include <SpaceGamePresentation/presentation/LevelPresentationHost.h>

#include <CoreMinimal.h>
#include <GameFramework/Actor.h>

#include <expected>

#include "LevelPresentationActor.generated.h"

class ACameraActor;
class UInstancedStaticMeshComponent;
class UExplosionEffectRendererComponent;

namespace ioj {
class AGpuStarfieldActor;
class UCollisionGridVisualizationComponent;
class USandboxISMCComponent;
class USpaceGameLevelConfig;
class USparkRendererComponent;
class ATestSpaceShip;

UCLASS(NotPlaceable, Transient)
class SPACEGAME_API ALevelPresentationActor final : public AActor {
    GENERATED_BODY()
  public:
    ALevelPresentationActor();

    void report_world_ready();
    auto initialize_level(presentation::LevelInit const& level,
                          presentation::LevelFrame const& frame) -> std::expected<void, FString>;
    void present_level(double delta_seconds, presentation::LevelFrame const& frame);
    void release_level();
    auto has_level() const -> bool { return presentation_mode_.IsSet(); }

    void draw_overlay(FCanvas& canvas, TObjectPtr<UTextureRenderTarget2D>& output) const {
        presentation_host_.draw_overlay(canvas, output);
    }

  private:
    void EndPlay(EEndPlayReason::Type end_play_reason) override;
    void bind_presentation_components();
    void refresh_collision_grid_visualization();
    auto is_presentation_enabled() const -> bool {
        return has_level() && presentation_mode_.GetValue() == levels::PresentationMode::Visual;
    }

    UPROPERTY(Transient)
    TObjectPtr<UCollisionGridVisualizationComponent> collision_grid_visualization{nullptr};

    UPROPERTY(Transient)
    TObjectPtr<USandboxISMCComponent> laser_instances_;

    UPROPERTY(Transient)
    TObjectPtr<USparkRendererComponent> spark_renderer_;

    UPROPERTY(Transient)
    TObjectPtr<UExplosionEffectRendererComponent> explosion_renderer_;

    UPROPERTY(Transient)
    TObjectPtr<UInstancedStaticMeshComponent> capital_instances_;

    UPROPERTY(Transient)
    TObjectPtr<USandboxISMCComponent> fighter_instances_;

    UPROPERTY(Transient)
    TObjectPtr<UInstancedStaticMeshComponent> turret_instances_;

    UPROPERTY(Transient)
    TObjectPtr<UInstancedStaticMeshComponent> mine_instances_;

    UPROPERTY(Transient)
    TObjectPtr<UInstancedStaticMeshComponent> missile_instances_;

    UPROPERTY(Transient)
    TObjectPtr<UInstancedStaticMeshComponent> soft_target_instances_;

    UPROPERTY(Transient)
    TObjectPtr<USpaceGameLevelConfig> level_config_;

    FCollisionOverlayVisibility collision_overlays_{};
    settings::CollisionVisualization collision_visualization_{};
    FLevelPresentationHost presentation_host_;
    sim::CollisionGridSpec grid_{};
    TOptional<levels::PresentationMode> presentation_mode_;

    UPROPERTY(Transient)
    TObjectPtr<ATestSpaceShip> player_ship_;

    UPROPERTY(Transient)
    TObjectPtr<ACameraActor> observer_camera_;

    UPROPERTY(Transient)
    TObjectPtr<AGpuStarfieldActor> starfield_;
};

} // namespace ioj
