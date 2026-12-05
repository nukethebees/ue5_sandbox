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
    world_meshes.mine = LoadObject<UStaticMesh>(
        nullptr, TEXT("/SpaceGame/Entities/Prototype/SM_Mine.SM_Mine"), nullptr, LOAD_NoWarn);
    world_meshes.player_bomb =
        LoadObject<UStaticMesh>(nullptr,
                                TEXT("/SpaceGame/Entities/Prototype/SM_PlayerBomb.SM_PlayerBomb"),
                                nullptr,
                                LOAD_NoWarn);
    world_meshes.asteroid =
        LoadObject<UStaticMesh>(nullptr,
                                TEXT("/SpaceGame/Entities/Prototype/SM_Asteroid.SM_Asteroid"),
                                nullptr,
                                LOAD_NoWarn);
    world_meshes.generator =
        LoadObject<UStaticMesh>(nullptr,
                                TEXT("/SpaceGame/Entities/Prototype/SM_Generator.SM_Generator"),
                                nullptr,
                                LOAD_NoWarn);
    world_meshes.relay = LoadObject<UStaticMesh>(
        nullptr, TEXT("/SpaceGame/Entities/Prototype/SM_Relay.SM_Relay"), nullptr, LOAD_NoWarn);
    world_meshes.points_factory = LoadObject<UStaticMesh>(
        nullptr,
        TEXT("/SpaceGame/Entities/Prototype/SM_PointsFactory.SM_PointsFactory"),
        nullptr,
        LOAD_NoWarn);
    world_meshes.consumer =
        LoadObject<UStaticMesh>(nullptr,
                                TEXT("/SpaceGame/Entities/Prototype/SM_Consumer.SM_Consumer"),
                                nullptr,
                                LOAD_NoWarn);
    world_meshes.producer =
        LoadObject<UStaticMesh>(nullptr,
                                TEXT("/SpaceGame/Entities/Prototype/SM_Producer.SM_Producer"),
                                nullptr,
                                LOAD_NoWarn);
    world_meshes.transport =
        LoadObject<UStaticMesh>(nullptr,
                                TEXT("/SpaceGame/Entities/Prototype/SM_Transport.SM_Transport"),
                                nullptr,
                                LOAD_NoWarn);
    world_meshes.missile_platform = world_meshes.points_factory;
    world_meshes.missile = world_meshes.player_bomb;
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
        REQUIRE_CONFIG(tube_spinners.mesh, "tube_spinners.mesh is null");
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
