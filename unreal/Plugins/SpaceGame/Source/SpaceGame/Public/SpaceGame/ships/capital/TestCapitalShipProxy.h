#pragma once

#include "SpaceGamePresentation/entities/TeamColours.h"
#include <SpaceGame/simulation/SpaceGameLevelConfig.h>

#include <CoreMinimal.h>
#include <GameFramework/Actor.h>

#if WITH_EDITOR
#include <ioj/sim/levels/simulation_settings.h>

#include <vector>
#endif

#include "TestCapitalShipProxy.generated.h"

class UStaticMeshComponent;

namespace ioj {
UCLASS()
class ATestCapitalShipProxy : public AActor {
    GENERATED_BODY()
  public:
    ATestCapitalShipProxy();

    SPACEGAME_API void refresh_preview();
    auto get_team() const noexcept { return team; }

    void set_team(ETestTeam const new_team) noexcept { team = new_team; }
    SPACEGAME_API void set_preview_palette(FTeamColours const& colours);

#if WITH_EDITOR
    SPACEGAME_API void set_preview_settings(settings::Settings const& settings);
    void Tick(float delta_seconds) override;
    auto ShouldTickIfViewportsOnly() const -> bool override { return true; }
    void PostRegisterAllComponents() override;

    UFUNCTION(CallInEditor, Category = "Ship")
    void diagnose_fighter_spawn_points();

#endif

  protected:
    void OnConstruction(FTransform const& transform) override;

    FTeamColours preview_colours_{make_team_colours({})};

    UPROPERTY(EditAnywhere, Category = "Ship")
    TObjectPtr<UStaticMeshComponent> mesh{nullptr};

    UPROPERTY(EditAnywhere, Category = "Level Authoring")
    ETestTeam team{ETestTeam::White};

#if WITH_EDITORONLY_DATA
    UPROPERTY(VisibleInstanceOnly, Transient, Category = "Ship|Configuration")
    FString spawn_configuration_status;

    UPROPERTY(EditAnywhere, Category = "Ship|Spawn Preview")
    bool show_fighter_spawn_preview{true};

#endif

#if WITH_EDITOR
    void update_spawn_configuration_status();
    void draw_fighter_spawn_preview(float lifetime = 0.f);
    float preview_clearance_{sim::FighterSimConfig{}.avoidance_clearance_buffer};
    sim::collision::EntityAABBs preview_bounds_{};
    std::vector<settings::FighterLaunchPoint> preview_launch_points_;
    uint32 preview_launch_count_{};
#endif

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

    UPROPERTY(EditAnywhere, Category = "Level Authoring", meta = (ClampMin = "0.0"))
    TOptional<float> initial_spawn_delay;

    UPROPERTY(EditAnywhere, Category = "Level Authoring", meta = (ClampMin = "0.0"))
    TOptional<float> spawn_cooldown;
};

} // namespace ioj
