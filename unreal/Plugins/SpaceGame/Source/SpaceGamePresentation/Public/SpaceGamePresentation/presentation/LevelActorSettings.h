#pragma once
#include <ioj/presentation/entity_overlay_health_maximums.h>
#include <ioj/settings/settings.h>
#include <SpaceGamePresentation/presentation/LevelPresentationSettings.h>
#include <SpaceGamePresentation/support/DrawDebugConfig.h>
#include <SpaceGameRendering/SparkBurstStyle.h>
#include <SpaceGameRendering/SparkRendererSettings.h>

#include <SandboxCoreEngine/collision_settings.h>
#include <SandboxShaders/EnergyBomb/EnergyBombRendererComponent.h>
#include <SandboxShaders/SpaceDust/SpaceDustComponent.h>

#include <CoreMinimal.h>

#include "LevelActorSettings.generated.h"

class UMaterialInterface;
class UStaticMesh;
namespace ioj {
class UTestTeamVisualData;

USTRUCT(BlueprintType)
struct SPACEGAMEPRESENTATION_API FPlayerShipConfig {
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, Category = "Visuals")
    FLinearColor engine_colour{FLinearColor::Blue};

    UPROPERTY(EditAnywhere, Category = "Visuals")
    FEnergyBombSettings death_bomb{2500.f, 1.2f};

    UPROPERTY(EditAnywhere, Category = "Visuals", meta = (ShowOnlyInnerProperties))
    FSpaceDustSettings space_dust;

    UPROPERTY(EditAnywhere, Category = "Visuals")
    TObjectPtr<UTestTeamVisualData> team_visual_data{nullptr};
};

USTRUCT(BlueprintType)
struct SPACEGAMEPRESENTATION_API FLaserProjectileConfig {
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, Category = "Visuals")
    TObjectPtr<UStaticMesh> mesh{nullptr};

    UPROPERTY(EditAnywhere, Category = "Visuals")
    TObjectPtr<UMaterialInterface> material{nullptr};

    UPROPERTY(EditAnywhere, Category = "Visuals|Sparks", meta = (ShowOnlyInnerProperties))
    FSparkBurstStyle impact_sparks;
};

USTRUCT(BlueprintType)
struct SPACEGAMEPRESENTATION_API FCapitalShipConfig {
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, Category = "Visuals")
    TObjectPtr<UStaticMesh> mesh{nullptr};

    UPROPERTY(EditAnywhere, Category = "Visuals")
    TObjectPtr<UMaterialInterface> material{nullptr};

    UPROPERTY(EditAnywhere, Category = "Visuals")
    FEnergyBombSettings small_death_bomb{800.f, 0.45f};

    UPROPERTY(EditAnywhere, Category = "Visuals")
    FEnergyBombSettings main_death_bomb{};

    UPROPERTY(EditAnywhere, Category = "Visuals")
    TObjectPtr<UTestTeamVisualData> team_visual_data{nullptr};

    UPROPERTY(EditAnywhere, Category = "Collision")
    FCollisionSettings collision_settings;

    UPROPERTY(EditAnywhere, Category = "Fighters")
    TArray<FTransform> fighter_spawn_slots_relative_transforms;

    UPROPERTY(EditAnywhere, Category = "Debug")
    FDrawDebugConfig debug_drawer;

    UPROPERTY(EditAnywhere, Category = "Debug")
    FVector debug_status_text_offset{0.0, 0.0, 500.0};
};

USTRUCT(BlueprintType)
struct SPACEGAMEPRESENTATION_API FFighterConfig {
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, Category = "Visuals")
    TObjectPtr<UStaticMesh> mesh{nullptr};

    UPROPERTY(EditAnywhere, Category = "Visuals")
    FEnergyBombSettings death_bomb{1200.f, 0.8f};

    UPROPERTY(EditAnywhere, Category = "Visuals")
    TObjectPtr<UTestTeamVisualData> team_visual_data{nullptr};

    UPROPERTY(EditAnywhere, Category = "Debug")
    FDrawDebugConfig debug_drawer;
};

USTRUCT(BlueprintType)
struct SPACEGAMEPRESENTATION_API FRepairCraftConfig {
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, Category = "Visuals")
    TObjectPtr<UStaticMesh> mesh{nullptr};

    UPROPERTY(EditAnywhere, Category = "Visuals", meta = (ClampMin = "0.1", Units = "cm"))
    float beam_radius{30.f};

    UPROPERTY(EditAnywhere, Category = "Visuals")
    FEnergyBombSettings death_bomb{1600.f, 1.f};
};

USTRUCT(BlueprintType)
struct SPACEGAMEPRESENTATION_API FTurretConfig {
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, Category = "Visuals")
    TObjectPtr<UStaticMesh> mesh{nullptr};

    UPROPERTY(EditAnywhere, Category = "Visuals", meta = (ClampMin = "0.1", Units = "cm"))
    float beam_radius{15.f};

    UPROPERTY(EditAnywhere, Category = "Visuals")
    FEnergyBombSettings death_bomb{2000.f, 1.f};

    UPROPERTY(EditAnywhere, Category = "Visuals")
    FVector death_effect_offset{FVector::ZeroVector};

    UPROPERTY(EditAnywhere, Category = "Visuals")
    TObjectPtr<UTestTeamVisualData> team_visual_data{nullptr};

    UPROPERTY(EditAnywhere, Category = "Combat")
    FTransform fire_point_offset{FTransform::Identity};

    UPROPERTY(EditAnywhere, Category = "Debug")
    bool show_collision{false};

    UPROPERTY(EditAnywhere, Category = "Debug")
    FDrawDebugConfig debug_drawer;

    UPROPERTY(EditAnywhere, Category = "Debug")
    FVector debug_status_text_offset{0.0, 0.0, 500.0};
};

USTRUCT(BlueprintType)
struct SPACEGAMEPRESENTATION_API FTubeSpinnerConfig {
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, Category = "Visuals")
    TObjectPtr<UStaticMesh> mesh{nullptr};

    UPROPERTY(EditAnywhere, Category = "Combat")
    TArray<FTransform> fire_point_offsets;

    UPROPERTY(EditAnywhere, Category = "Debug")
    FDrawDebugConfig debug_drawer;
};

} // namespace ioj

struct SPACEGAMEPRESENTATION_API FLevelVisualConfig {
    ioj::FPlayerShipConfig player_ship;
    ioj::FLaserProjectileConfig laser_projectiles;
    ioj::FCapitalShipConfig capital_ships;
    ioj::FFighterConfig fighters;
    ioj::FRepairCraftConfig repair_craft;
    ioj::FTurretConfig turrets;
    ioj::FTubeSpinnerConfig tube_spinners;
    bool fighter_debug_targets{};
    bool fighter_debug_locations{};
    bool turret_debug_targets{};
    bool turret_debug_entities{};
    bool show_player_target_lines{};
    ioj::FEntityOverlaySettings entity_overlay;
    ioj::settings::Presentation presentation;
    ioj::presentation::EntityOverlayHealthMaximums health_maximums;
    int32 laser_instance_reserve{};
    ioj::FSparkRendererSettings sparks;
};
