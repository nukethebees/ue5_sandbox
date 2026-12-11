#include "SpaceGame/simulation/SpaceGameLevelConfig.h"

#include <SpaceGame/defences/turrets/TestStaticTurretsProxy.h>
#include <SpaceGame/ships/player/SpaceGamePlayerController.h>
#include <SpaceGame/ships/player/TestSpaceShip.h>
#include <SpaceGame/simulation/SimulationActorClasses.h>

#include <SandboxCoreEngine/VectorConversion.h>

#include <Engine/StaticMesh.h>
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

USpaceGameLevelConfig::USpaceGameLevelConfig() {
    auto const load_mesh{[](TCHAR const* path) { return LoadObject<UStaticMesh>(nullptr, path); }};
    world_meshes.mine = load_mesh(TEXT("/SpaceGame/Entities/mine/SM_mine.SM_mine"));
    world_meshes.asteroid = load_mesh(TEXT("/SpaceGame/Entities/asteroid/SM_asteroid.SM_asteroid"));
    world_meshes.resource_deposit = load_mesh(
        TEXT("/SpaceGame/Entities/resource_deposit/SM_resource_deposit.SM_resource_deposit"));
    world_meshes.generator =
        load_mesh(TEXT("/SpaceGame/Entities/power/power_generator.power_generator"));
    world_meshes.relay = load_mesh(TEXT("/SpaceGame/Entities/power/SM_power_relay.SM_power_relay"));
    world_meshes.points_factory =
        load_mesh(TEXT("/SpaceGame/Entities/points_factory/SM_points_gen.SM_points_gen"));
    world_meshes.consumer =
        load_mesh(TEXT("/SpaceGame/Entities/resource/SM_resource_building.SM_resource_building"));
    world_meshes.transport = load_mesh(
        TEXT("/SpaceGame/Entities/resource_hauler/SM_resource_hauler.SM_resource_hauler"));
    world_meshes.missile_platform = load_mesh(
        TEXT("/SpaceGame/Entities/missile_platform/SM_missile_platform.SM_missile_platform"));
    world_meshes.missile =
        load_mesh(TEXT("/SpaceGame/Entities/lasers/SM_BatchLaser.SM_BatchLaser"));
    repair_craft.mesh = load_mesh(
        TEXT("/SpaceGame/Entities/fighters/SM_capital_ship_fighter.SM_capital_ship_fighter"));
    world_meshes.producer = world_meshes.consumer;
}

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
        REQUIRE_CONFIG(classes.player_controller_class, "classes.player_controller_class is null");
        REQUIRE_CONFIG(laser_projectiles.mesh, "laser_projectiles.mesh is null");
        REQUIRE_CONFIG(laser_projectiles.material, "laser_projectiles.material is null");
        REQUIRE_CONFIG(entity_overlay.soft_target.mesh, "entity_overlay.soft_target.mesh is null");
        REQUIRE_CONFIG(entity_overlay.soft_target.material,
                       "entity_overlay.soft_target.material is null");
    }
    REQUIRE_CONFIG(presentation.laser_projectiles.max_cull_distance >=
                       presentation.laser_projectiles.min_cull_distance,
                   "laser_projectiles cull distance range is invalid");
    REQUIRE_CONFIG(collision_class_lists_are_valid(collision_grid),
                   "collision_grid static collision actor class lists are invalid or overlap");

#undef REQUIRE_CONFIG
}

#if WITH_EDITOR
EDataValidationResult USpaceGameLevelConfig::IsDataValid(FDataValidationContext& context) const {
    auto result{Super::IsDataValid(context)};

    TArray<FString> errors;
    get_validation_errors(errors);
    for (auto const& error : errors) {
        context.AddError(FText::FromString(error));
    }

    if (!errors.IsEmpty()) {
        return EDataValidationResult::Invalid;
    }
    return result == EDataValidationResult::NotValidated ? EDataValidationResult::Valid : result;
}
#endif

} // namespace ioj
