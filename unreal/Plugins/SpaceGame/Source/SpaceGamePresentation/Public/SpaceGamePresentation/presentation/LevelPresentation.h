#pragma once
#include <ioj/enum_array.h>
#include <ioj/presentation/level_frame.h>
#include <ioj/team_array.h>
#include <SpaceGamePresentation/audio/GameAudio.h>
#include <SpaceGamePresentation/presentation/CapitalPresentation.h>
#include <SpaceGamePresentation/presentation/FighterPresentation.h>
#include <SpaceGamePresentation/presentation/LaserPresentation.h>
#include <SpaceGamePresentation/presentation/LevelPresentationSettings.h>
#include <SpaceGamePresentation/presentation/PlayerPresentation.h>
#include <SpaceGamePresentation/presentation/SpinnerPresentation.h>
#include <SpaceGamePresentation/presentation/TurretPresentation.h>
#include <SpaceGameRendering/SparkEffects.h>

class UEnergyBombRendererComponent;

namespace ioj {
class UCollisionGridVisualizationComponent;

struct SPACEGAMEPRESENTATION_API FLevelPresentationComponents {
    auto is_valid() const -> bool;

    USandboxISMCComponent* lasers{};
    UInstancedStaticMeshComponent* beams{};
    UEnergyBombRendererComponent* bombs{};
    UInstancedStaticMeshComponent* capital_ships{};
    UInstancedStaticMeshComponent* dying_capital_ships{};
    USandboxISMCComponent* fighters{};
    UInstancedStaticMeshComponent* repair_craft{};
    TArray<TObjectPtr<UInstancedStaticMeshComponent>> world_meshes;
    UInstancedStaticMeshComponent* turrets{};
    UInstancedStaticMeshComponent* spinners{};
    USparkRendererComponent* sparks{};
    UInstancedStaticMeshComponent* soft_targets{};
    UCollisionGridVisualizationComponent* collision_grid{};
};

struct SPACEGAMEPRESENTATION_API FLevelPresentation {
    FLevelPresentation(FLevelPresentationComponents const& components,
                       FLevelVisualConfig config,
                       TOptional<FPlayerPresentationResources> player_resources,
                       presentation::LevelFrame const& frame,
                       FGameAudioFacade audio);
    FLevelPresentation(FLevelPresentation const&) = delete;
    FLevelPresentation(FLevelPresentation&&) = delete;
    auto operator=(FLevelPresentation const&) -> FLevelPresentation& = delete;
    auto operator=(FLevelPresentation&&) -> FLevelPresentation& = delete;

    void tick(float dt, presentation::LevelFrame const& frame);
    FLevelVisualConfig const config;
  private:
    FGameAudioFacade audio_;
    TeamArray<FLinearColor> const team_colours_;
  public:
    FSparkEffects sparks;
    FLaserPresentation lasers;
    FCapitalPresentation capital_ships;
    FFighterPresentation capital_ship_fighters;
    FTurretPresentation turrets;
    FSpinnerPresentation spinners;
  private:
    struct BeamInstance {
        bool operator==(BeamInstance const&) const = default;

        Vector3f start;
        Vector3f end;
        float radius;
        Team team;
        sim::beams::BeamStyle style;
    };

    void play_death_effects(presentation::FrameEvents const& events);
    void update_beams(presentation::LevelFrame const& frame);
    void update_world_meshes(presentation::LevelFrame const& frame);
    UEnergyBombRendererComponent& bombs_;
    EnumArray<TArray<FVector3f>, sim::EntityType> death_centres_;
    UInstancedStaticMeshComponent& beams_;
    TArray<BeamInstance> beam_instances_;
    UInstancedStaticMeshComponent& repair_craft_;
    TArray<TObjectPtr<UInstancedStaticMeshComponent>> world_meshes_;
    double spin_seconds_{};
    TOptional<FPlayerPresentation> player_;
};

} // namespace ioj
