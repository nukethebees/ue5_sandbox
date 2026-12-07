#include "SandboxEditor/levels/S7EntityGeometryExport.h"

#include "SandboxEditor/logging/SandboxEditorLogCategories.h"
#include <ioj/expected.h>
#include <ioj/levels/authoring/level_definition_writer.h>
#include <ioj/settings/settings.h>
#include <ioj/sim/levels/level_validation.h>
#include <SpaceGame/ships/player/TestSpaceShip.h>
#include <SpaceGame/simulation/LevelCollisionHost.h>
#include <SpaceGame/simulation/SpaceGameLevelConfig.h>
#include <SpaceGamePresentation/presentation/LevelActorSettings.h>
#include <SpaceGamePresentation/presentation/WorldEntityMeshes.h>

#include <SandboxCore/editor_paths.h>
#include <SandboxCoreEngine/strings.h>
#include <SandboxCoreEngine/TransformConversion.h>

#include <Components/StaticMeshComponent.h>
#include <Engine/StaticMesh.h>
#include <Engine/StaticMeshSocket.h>
#include <HAL/FileManager.h>
#include <HAL/IConsoleManager.h>
#include <Misc/FileHelper.h>
#include <Misc/Paths.h>

#include <initializer_list>

namespace ioj::editor {
namespace entity_sockets {
using Geometry = settings::EntityGeometry;

struct SocketBinding {
    FName name;
    settings::AttachmentTransform Geometry::* transform{};
    float Geometry::* distance{};
    Vector3f Geometry::* location{};
};

enum class ExportPolicy { UseDefault, RequireSocket };

struct MissingSocket {
    FString message;
    ExportPolicy policy;
};

auto read_mesh_contracts(USpaceGameLevelConfig const& config, Geometry* geometry)
    -> TArray<MissingSocket> {
    TArray<MissingSocket> missing;
    auto read_mesh = [&](TCHAR const* role,
                         UStaticMesh const* mesh,
                         ExportPolicy policy,
                         std::initializer_list<SocketBinding> bindings) {
        if (!IsValid(mesh)) {
            return;
        }

        for (auto const& binding : bindings) {
            auto const* point{mesh->FindSocket(binding.name)};
            if (!point) {
                missing.Add({FString::Printf(TEXT("%s mesh %s is missing socket %s."),
                                             role,
                                             *mesh->GetPathName(),
                                             *binding.name.ToString()),
                             policy});
                continue;
            }

            if (geometry && binding.transform) {
                auto const local{to_native(FTransform{
                    point->RelativeRotation, point->RelativeLocation, point->RelativeScale})};
                geometry->*binding.transform = {
                    local.location, local.rotation.components, local.scale};
            } else if (geometry && binding.distance) {
                geometry->*binding.distance = static_cast<float>(point->RelativeLocation.Size());
            } else if (geometry && binding.location) {
                geometry->*binding.location = Vector3f{point->RelativeLocation};
            }
        }
    };

    using enum ExportPolicy;
    using Sockets = ATestSpaceShip::Sockets;
    if (auto const* player{config.classes.player_ship_class.GetDefaultObject()}) {
        read_mesh(TEXT("Player ship"),
                  player->get_collision_mesh(),
                  RequireSocket,
                  {{Sockets::left, &Geometry::player_left_socket},
                   {Sockets::middle, &Geometry::player_middle_socket},
                   {Sockets::right, &Geometry::player_right_socket}});
    }
    read_mesh(TEXT("Fighter"),
              config.fighters.mesh,
              RequireSocket,
              {{TEXT("Gun"), nullptr, &Geometry::fighter_fire_point_distance}});
    read_mesh(
        TEXT("Turret"),
        config.turrets.mesh,
        RequireSocket,
        {{.name = FTurretConfig::fire_point_socket, .location = &Geometry::turret_fire_point}});
    read_mesh(TEXT("Turret"),
              config.turrets.mesh,
              UseDefault,
              {{TEXT("PowerIn"), &Geometry::turret_power_socket}});

    auto const& meshes{config.world_meshes};
    read_mesh(TEXT("Generator"),
              meshes.generator,
              RequireSocket,
              {{TEXT("PowerIn"), &Geometry::generator_power_in_socket},
               {TEXT("PowerOut"), &Geometry::generator_power_out_socket}});
    read_mesh(TEXT("Relay"),
              meshes.relay,
              RequireSocket,
              {{TEXT("PowerIn"), &Geometry::relay_power_in_socket},
               {TEXT("PowerOut"), &Geometry::relay_power_out_socket}});
    read_mesh(TEXT("Points factory"),
              meshes.points_factory,
              UseDefault,
              {{TEXT("PowerIn"), &Geometry::points_factory_power_socket}});
    read_mesh(TEXT("Resource consumer"),
              meshes.consumer,
              UseDefault,
              {{TEXT("PowerIn"), &Geometry::resource_building_power_socket},
               {TEXT("Dock"), &Geometry::resource_building_dock_socket}});
    // Both resource meshes use the consumer's exported transforms.
    read_mesh(TEXT("Resource producer"),
              meshes.producer,
              UseDefault,
              {{TEXT("PowerIn")}, {TEXT("Dock")}});
    read_mesh(TEXT("Missile platform"),
              meshes.missile_platform,
              UseDefault,
              {{TEXT("PowerIn"), &Geometry::missile_platform_power_socket},
               {TEXT("Fire"), &Geometry::missile_platform_fire_socket}});
    return missing;
}
}

void warn_about_missing_entity_sockets(USpaceGameLevelConfig const& config) {
    for (auto const& missing : entity_sockets::read_mesh_contracts(config, nullptr)) {
        UE_LOG(LogS7LevelAuthoring, Warning, TEXT("Check Scene: %s"), *missing.message);
    }
}

auto entity_geometry_path() -> FString {
    return level_scripts_directory() / TEXT("Settings/entity-geometry.scm");
}

auto export_entity_geometry(FString const& path) -> S7AuthoringResult<void> {
    using Result = S7AuthoringResult<void>;

    auto const* config{s7_level_config::load_canonical()};
    if (!IsValid(config) || !config->classes.player_ship_class) {
        return ioj::err<Result>(TEXT("Canonical level resources or player class are unavailable."));
    }
    auto const* player{config->classes.player_ship_class.GetDefaultObject()};
    auto const mesh{player->get_presentation_resources().mesh};
    using enum sim::EntityType;
    FLevelCollisionHost::EntityMeshes meshes{};
    meshes[PlayerShip] = player->get_collision_mesh();
    meshes[CapitalShip] = config->capital_ships.mesh;
    meshes[Fighter] = config->fighters.mesh;
    meshes[RepairCraft] = config->repair_craft.mesh;
    meshes[Turret] = config->turrets.mesh;
    meshes[TubeSpinner] = config->tube_spinners.mesh;
    meshes[Mine] = config->world_meshes.mine;
    meshes[Asteroid] = config->world_meshes.asteroid;
    meshes[ResourceDeposit] = config->world_meshes.mesh(EWorldMesh::ResourceDeposit);
    meshes[PowerNode] = config->world_meshes.generator;
    meshes[PointsFactory] = config->world_meshes.points_factory;
    meshes[ResourceBuilding] = config->world_meshes.consumer;
    meshes[Transport] = config->world_meshes.transport;
    meshes[MissilePlatform] = config->world_meshes.missile_platform;
    meshes[Missile] = config->world_meshes.missile;
    for (auto const type : EnumTraits<sim::EntityType>::values) {
        if ((type == PlayerShip || type == CapitalShip || type == Fighter || type == Turret ||
             type == TubeSpinner) &&
            !IsValid(meshes[type])) {
            return ioj::err<Result>(FString::Printf(TEXT("Missing collision mesh for %s."),
                                                    *to_fstring(to_serialized_string(type))));
        }
    }
    auto const bounds{FLevelCollisionHost::extract_entity_bounds(meshes)};
    if (!bounds) {
        return ioj::err<Result>(bounds.error().format());
    }
    auto const relay{
        FLevelCollisionHost::extract_mesh_bounds(config->world_meshes.relay, TEXT("Relay"))};
    if (!relay) {
        return ioj::err<Result>(relay.error());
    }
    auto box = [&](sim::EntityType type) -> settings::MeshBounds {
        return {bounds->centre(type), bounds->half_extents(type)};
    };
    auto attachment = [](FTransform const& input) -> settings::AttachmentTransform {
        auto const value{to_native(input)};
        return {value.location, value.rotation.components, value.scale};
    };
    settings::Settings settings;
    auto& geometry{settings.entity_geometry};
    geometry.player_ship = box(PlayerShip);
    geometry.capital_ship = box(CapitalShip);
    geometry.fighter = box(Fighter);
    geometry.repair_craft = box(RepairCraft);
    geometry.turret = box(Turret);
    geometry.tube_spinner = box(TubeSpinner);
    geometry.mine = box(Mine);
    geometry.asteroid = box(Asteroid);
    geometry.resource_deposit = box(ResourceDeposit);
    geometry.generator = box(PowerNode);
    geometry.relay = *relay;
    geometry.points_factory = box(PointsFactory);
    geometry.resource_building = box(ResourceBuilding);
    geometry.transport = box(Transport);
    geometry.missile_platform = box(MissilePlatform);
    geometry.missile = box(Missile);

    for (auto const& missing : entity_sockets::read_mesh_contracts(*config, &geometry)) {
        if (missing.policy == entity_sockets::ExportPolicy::RequireSocket) {
            return ioj::err<Result>(missing.message);
        }
    }

    for (auto const& slot : config->capital_ships.fighter_spawn_slots_relative_transforms) {
        geometry.fighter_launch_slots.push_back(attachment(slot));
    }
    for (auto const& point : config->tube_spinners.fire_point_offsets) {
        geometry.spinner_fire_points.push_back(attachment(point));
    }

    geometry.player_body = attachment(mesh->GetRelativeTransform());

    if (auto valid{sim::validate_entity_geometry(settings)}; !valid) {
        return ioj::err<Result>(to_fstring(valid.error().front()));
    }

    auto const source{to_fstring("(export entity-geometry)\n(define entity-geometry " +
                                 levels::authoring::serialize_entity_geometry(geometry) + ")\n")};
    FString existing;
    if (FFileHelper::LoadFileToString(existing, *path) && source == existing) {
        return {};
    }
    auto const temp{FPaths::CreateTempFilename(*FPaths::GetPath(path))};
    if (!FFileHelper::SaveStringToFile(
            source, *temp, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) ||
        !IFileManager::Get().Move(*path, *temp)) {
        IFileManager::Get().Delete(*temp);
        return ioj::err<Result>(FString::Printf(TEXT("Cannot write geometry to %s."), *path));
    }
    return {};
}

static FAutoConsoleCommand export_geometry_command{
    TEXT("Sandbox.ExportEntityGeometry"),
    TEXT("Export the shared ship geometry for native simulation."),
    FConsoleCommandDelegate::CreateLambda([] {
        auto const path{entity_geometry_path()};
        if (auto result{export_entity_geometry(path)}; !result) {
            UE_LOG(LogTemp, Error, TEXT("%s"), *result.error());
        } else {
            UE_LOG(LogTemp, Display, TEXT("Exported entity geometry to %s"), *path);
        }
    })};
}
