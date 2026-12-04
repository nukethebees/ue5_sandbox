#pragma once

#include "SpaceGamePresentation/entities/TestTeam.h"
#include <SpaceGame/simulation/SpaceGameLevelConfig.h>

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "TestStaticTurretsProxy.generated.h"

class UStaticMeshComponent;
class UCapsuleComponent;
class USphereComponent;
class USceneComponent;
class UArrowComponent;

namespace ioj {
UENUM()
enum class ETurretWeapon : uint8 {
    Projectile,
    Beam,
};

UCLASS()
class ATestStaticTurretsProxy : public AActor {
  public:
    GENERATED_BODY()

    ATestStaticTurretsProxy();

    auto get_team() const { return team; }
    void set_level_config_asset(USpaceGameLevelConfig* const config) noexcept {
        level_config_asset = config;
    }
    void set_preview_ranges(float detection_radius, float beam_distance) {
        preview_radius_ = detection_radius;
        preview_beam_distance_ = beam_distance;
    }
    void set_team(ETestTeam const new_team) noexcept { team = new_team; }

  protected:
    float preview_radius_{sim::TurretSimConfig{}.detection_radius};
    float preview_beam_distance_{sim::TurretSimConfig{}.beam_max_distance.get()};

    void OnConstruction(FTransform const& transform) override;
    void configure_component(UPrimitiveComponent& component);
    void apply_actor_configuration();

#if WITH_EDITOR
    UFUNCTION(CallInEditor, Category = "Proxy")
    void apply_asset_configuration();
    UFUNCTION(CallInEditor, Category = "Proxy")
    void apply_asset_configuration_to_all_instances();
#endif

    UPROPERTY(VisibleInstanceOnly, Category = "Proxy")
    TObjectPtr<USpaceGameLevelConfig> level_config_asset{nullptr};

    UPROPERTY(EditAnywhere, Category = "Proxy")
    TObjectPtr<UStaticMeshComponent> mesh{nullptr};

    UPROPERTY(EditAnywhere, Category = "Proxy")
    TObjectPtr<UCapsuleComponent> collision{nullptr};

    UPROPERTY(EditAnywhere, Category = "Proxy")
    TObjectPtr<USphereComponent> detection{nullptr};

    UPROPERTY(EditAnywhere, Category = "Proxy")
    TObjectPtr<UArrowComponent> fire_point{nullptr};

    UPROPERTY(EditAnywhere, Category = "Level Authoring")
    ETestTeam team{ETestTeam::White};

  public:
#if WITH_EDITORONLY_DATA
    UPROPERTY(EditInstanceOnly, Category = "Level Authoring", meta = (DisplayName = "Custom Name"))
    FName custom_name{NAME_None};

    UPROPERTY(EditInstanceOnly,
              Category = "Level Authoring",
              meta = (DisplayName = "Export", ToolTip = "Save this entity to editor-config.scm."))
    bool export_to_script{true};
#endif
#if WITH_EDITOR
    bool IsActorLabelEditable() const override { return false; }
#endif

    UPROPERTY(EditAnywhere, Category = "Level Authoring", meta = (ClampMin = "0.0", Units = "s"))
    double spawn_time_seconds{};

    UPROPERTY(EditAnywhere, Category = "Level Authoring", meta = (ClampMin = "1"))
    TOptional<int32> health;

    UPROPERTY(EditAnywhere, Category = "Level Authoring")
    ETurretWeapon weapon{ETurretWeapon::Projectile};

    UPROPERTY(EditAnywhere,
              Category = "Level Authoring",
              meta = (ClampMin = "0", EditCondition = "weapon == ETurretWeapon::Projectile"))
    TOptional<int32> laser_damage;

    UPROPERTY(EditAnywhere,
              Category = "Level Authoring",
              meta = (ClampMin = "0", EditCondition = "weapon == ETurretWeapon::Beam"))
    TOptional<int32> beam_damage_per_tick;

    UPROPERTY(EditAnywhere,
              Category = "Level Authoring",
              meta = (ClampMin = "0",
                      DisplayName = "Beam Max Distance (cm)",
                      EditCondition = "weapon == ETurretWeapon::Beam"))
    TOptional<float> beam_max_distance;

    UPROPERTY(EditAnywhere,
              Category = "Level Authoring",
              meta = (UIMin = "0.1",
                      DisplayName = "Beam Radius (cm)",
                      EditCondition = "weapon == ETurretWeapon::Beam"))
    TOptional<float> beam_radius;
};

} // namespace ioj
