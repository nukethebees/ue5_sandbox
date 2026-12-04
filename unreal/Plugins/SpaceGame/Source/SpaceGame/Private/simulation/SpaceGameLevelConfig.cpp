#include "SpaceGame/simulation/SpaceGameLevelConfig.h"

#include <SpaceGame/defences/turrets/TestStaticTurretsProxy.h>
#include <SpaceGame/ships/player/SpaceGamePlayerController.h>
#include <SpaceGame/ships/player/TestSpaceShip.h>
#include <SpaceGame/simulation/SimulationActorClasses.h>

#include <SandboxCoreEngine/VectorConversion.h>

#include <Engine/StaticMeshActor.h>

#if WITH_EDITOR
#include <Misc/DataValidation.h>
#endif

namespace ioj {
auto s7_level_config::load_canonical() -> USpaceGameLevelConfig* {
    static TSoftObjectPtr<USpaceGameLevelConfig> const asset{
        FSoftObjectPath{canonical_object_path}};
    return asset.LoadSynchronous();
}

namespace {
auto collision_class_lists_are_valid(FCollisionGridConfig const& config) -> bool {
    for (auto const actor_class : config.harvested_collision_actor_classes) {
        if (!actor_class) {
            return false;
        }
    }
    for (auto const actor_class : config.omitted_collision_actor_classes) {
        if (!actor_class) {
            return false;
        }
    }

    for (auto const harvested_class : config.harvested_collision_actor_classes) {
        for (auto const omitted_class : config.omitted_collision_actor_classes) {
            if (harvested_class->IsChildOf(omitted_class) ||
                omitted_class->IsChildOf(harvested_class)) {
                return false;
            }
        }
    }

    return true;
}

}

FScenarioClassConfig::FScenarioClassConfig()
    : static_turret_proxy_class{ATestStaticTurretsProxy::StaticClass()} {}

FCollisionGridConfig::FCollisionGridConfig()
    : harvested_collision_actor_classes{AStaticMeshActor::StaticClass()}
    , omitted_collision_actor_classes{ATestSpaceShip::StaticClass()} {}

auto FCollisionGridConfig::is_valid() const noexcept -> bool {
    return collision_class_lists_are_valid(*this);
}

auto USpaceGameLevelConfig::is_valid(bool const require_presentation) const noexcept -> bool {
    TArray<FString> errors;
    get_validation_errors(errors, require_presentation);
    return errors.IsEmpty();
}

void USpaceGameLevelConfig::get_validation_errors(TArray<FString>& errors,
                                                  bool const require_presentation,
                                                  settings::Presentation const& presentation,
                                                  bool const uses_repair_craft) const {
#define REQUIRE_CONFIG(condition, message) \
    if (!(condition)) {                    \
        errors.Emplace(TEXT(message));     \
    }

    if (require_presentation) {
        REQUIRE_CONFIG(capital_ships.mesh, "capital_ships.mesh is null");
        REQUIRE_CONFIG(fighters.mesh, "fighters.mesh is null");
        REQUIRE_CONFIG(!uses_repair_craft || repair_craft.mesh,
                       "This level uses repair craft. Assign Repair Craft > Mesh on "
                       "DA_GameRuntimeLevelConfig.");
        REQUIRE_CONFIG(turrets.mesh, "turrets.mesh is null");
        REQUIRE_CONFIG(tube_spinners.mesh, "tube_spinners.mesh is null");
        REQUIRE_CONFIG(classes.player_controller_class, "classes.player_controller_class is null");
        REQUIRE_CONFIG(laser_projectiles.mesh, "laser_projectiles.mesh is null");
        REQUIRE_CONFIG(laser_projectiles.material, "laser_projectiles.material is null");
        REQUIRE_CONFIG(capital_ships.team_visual_data, "capital_ships.team_visual_data is null");
        REQUIRE_CONFIG(fighters.team_visual_data, "fighters.team_visual_data is null");
        REQUIRE_CONFIG(turrets.team_visual_data, "turrets.team_visual_data is null");
        REQUIRE_CONFIG(entity_overlay.soft_target.mesh, "entity_overlay.soft_target.mesh is null");
        REQUIRE_CONFIG(entity_overlay.soft_target.material,
                       "entity_overlay.soft_target.material is null");
    }
    REQUIRE_CONFIG(presentation.laser_projectiles.max_cull_distance >=
                       presentation.laser_projectiles.min_cull_distance,
                   "laser_projectiles cull distance range is invalid");
    REQUIRE_CONFIG(FMath::IsFinite(collision_grid.line_thickness) &&
                       collision_grid.line_thickness > 0.f,
                   "collision_grid.line_thickness must be finite and positive");
    REQUIRE_CONFIG(collision_class_lists_are_valid(collision_grid),
                   "collision_grid static collision actor class lists are invalid or overlap");

#undef REQUIRE_CONFIG
}

void USpaceGameLevelConfig::get_validation_warnings(
    TArray<FString>& warnings, settings::Presentation const& presentation) const {
#define WARN_CONFIG(condition, message)  \
    if (!(condition)) {                  \
        warnings.Emplace(TEXT(message)); \
    }

    WARN_CONFIG(presentation.capital_ships.n_small_explosions == 0 ||
                    capital_ships.small_death_explosion,
                "capital_ships.small_death_explosion is unassigned");
    WARN_CONFIG(capital_ships.main_death_explosion,
                "capital_ships.main_death_explosion is unassigned");
    WARN_CONFIG(turrets.death_effect, "turrets.death_effect is unassigned");
    WARN_CONFIG(player_ship.team_visual_data, "player_ship.team_visual_data is null");

#undef WARN_CONFIG
}

#if WITH_EDITOR
EDataValidationResult USpaceGameLevelConfig::IsDataValid(FDataValidationContext& context) const {
    auto result{Super::IsDataValid(context)};

    TArray<FString> errors;
    get_validation_errors(errors);
    for (auto const& error : errors) {
        context.AddError(FText::FromString(error));
    }

    TArray<FString> warnings;
    get_validation_warnings(warnings);
    for (auto const& warning : warnings) {
        context.AddWarning(FText::FromString(warning));
    }

    if (!errors.IsEmpty()) {
        return EDataValidationResult::Invalid;
    }
    return result == EDataValidationResult::NotValidated ? EDataValidationResult::Valid : result;
}
#endif

} // namespace ioj
