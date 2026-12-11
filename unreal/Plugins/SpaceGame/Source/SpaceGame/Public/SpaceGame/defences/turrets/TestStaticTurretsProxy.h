#pragma once

#include "SpaceGamePresentation/entities/TeamColours.h"
#include <SpaceGame/simulation/SpaceGameLevelConfig.h>

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "TestStaticTurretsProxy.generated.h"

class UStaticMeshComponent;
class UCapsuleComponent;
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

    SPACEGAME_API void refresh_preview();
    auto get_team() const { return team; }
    void set_level_config_asset(USpaceGameLevelConfig* const config) noexcept {
        level_config_asset = config;
    }
    void set_preview_settings(settings::Settings const& settings) {
        preview_radius_ = settings.turrets.detection_radius;
        fire_point_offset_ = settings.entity_definitions.turret.fire_point;
    }
    void set_team(ETestTeam const new_team) noexcept { team = new_team; }
    SPACEGAME_API void set_preview_palette(FTeamColours const& colours);
#if WITH_EDITOR
    void set_script_preview_range(TOptional<float> range) { script_preview_range_ = range; }
#endif

  protected:
    FTeamColours preview_colours_{make_team_colours({})};
    Vector3f fire_point_offset_{settings::TurretDefinition{}.fire_point};
    float preview_radius_{sim::TurretSimConfig{}.detection_radius};

    void OnConstruction(FTransform const& transform) override;
    void configure_component(UPrimitiveComponent& component);

#if WITH_EDITOR
    void PostRegisterAllComponents() override;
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

    UPROPERTY(EditAnywhere, Category = "Proxy|Preview")
    bool show_detection_sphere{false};

    UPROPERTY(EditAnywhere, Category = "Proxy")
    TObjectPtr<UArrowComponent> fire_point{nullptr};

    UPROPERTY(EditAnywhere, Category = "Level Authoring")
    ETestTeam team{ETestTeam::White};

  public:
#if WITH_EDITORONLY_DATA
    UPROPERTY(EditInstanceOnly,
              Category = "Range Preview",
              meta = (DisplayName = "Show Detection Range"))
    bool show_detection_range{false};

    UPROPERTY(EditInstanceOnly,
              Category = "Range Preview",
              meta = (DisplayName = "Show Weapon Reach"))
    bool show_weapon_reach{false};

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

  private:
#if WITH_EDITORONLY_DATA
    UPROPERTY(Transient)
    TObjectPtr<UStaticMeshComponent> detection_range_preview{nullptr};

    UPROPERTY(Transient)
    TObjectPtr<UStaticMeshComponent> weapon_reach_preview{nullptr};
#endif
#if WITH_EDITOR
    TOptional<float> script_preview_range_;
#endif
};

} // namespace ioj
