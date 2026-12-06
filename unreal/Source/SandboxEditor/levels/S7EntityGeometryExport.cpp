#include "SandboxEditor/levels/S7EntityGeometryExport.h"

#include <ioj/expected.h>
#include <ioj/levels/authoring/level_definition_writer.h>
#include <ioj/settings/settings.h>
#include <ioj/sim/levels/level_validation.h>
#include <SpaceGame/ships/player/TestSpaceShip.h>
#include <SpaceGame/simulation/LevelCollisionHost.h>
#include <SpaceGame/simulation/SpaceGameLevelConfig.h>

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
    geometry.generator = box(PowerNode);
    geometry.relay = *relay;
    geometry.points_factory = box(PointsFactory);
    geometry.resource_building = box(ResourceBuilding);
    geometry.transport = box(Transport);
    geometry.missile_platform = box(MissilePlatform);
    geometry.missile = box(Missile);

    auto const socket_transform{[&](UStaticMeshSocket const& point) {
        return attachment(
            FTransform{point.RelativeRotation, point.RelativeLocation, point.RelativeScale});
    }};
    auto const read_node_sockets{[&](UStaticMesh const* source,
                                     TCHAR const* role,
                                     settings::AttachmentTransform& power_in,
                                     settings::AttachmentTransform& power_out) -> Result {
        if (!source) {
            return {};
        }

        auto const* input{source->FindSocket(TEXT("PowerIn"))};
        auto const* output{source->FindSocket(TEXT("PowerOut"))};
        if (!input || !output) {
            auto const* missing{!input && !output ? TEXT("PowerIn and PowerOut")
                                                  : (!input ? TEXT("PowerIn") : TEXT("PowerOut"))};
            return ioj::err<Result>(
                FString::Printf(TEXT("Add the missing %s socket(s) to the assigned %s mesh %s."),
                                missing,
                                role,
                                *source->GetPathName()));
        }

        power_in = socket_transform(*input);
        power_out = socket_transform(*output);
        return {};
    }};
    if (auto result{read_node_sockets(meshes[PowerNode],
                                      TEXT("generator"),
                                      geometry.generator_power_in_socket,
                                      geometry.generator_power_out_socket)};
        !result) {
        return result;
    }

    if (auto result{read_node_sockets(config->world_meshes.relay,
                                      TEXT("relay"),
                                      geometry.relay_power_in_socket,
                                      geometry.relay_power_out_socket)};
        !result) {
        return result;
    }

    auto const socket{[&](UStaticMesh const* source,
                          std::initializer_list<FName> names,
                          settings::AttachmentTransform fallback = {}) {
        if (source) {
            for (auto const name : names) {
                if (auto const* point{source->FindSocket(name)}) {
                    return socket_transform(*point);
                }
            }
        }

        return fallback;
    }};
    auto const power_inputs{std::initializer_list<FName>{TEXT("PowerIn"), TEXT("Power")}};
    geometry.turret_power_socket = socket(meshes[Turret], power_inputs);
    geometry.points_factory_power_socket = socket(meshes[PointsFactory], power_inputs);
    geometry.resource_building_power_socket = socket(meshes[ResourceBuilding], power_inputs);
    geometry.resource_building_dock_socket = socket(meshes[ResourceBuilding], {TEXT("Dock")});
    geometry.missile_platform_fire_socket =
        socket(meshes[MissilePlatform], {TEXT("Fire")}, geometry.missile_platform_fire_socket);
    geometry.missile_platform_power_socket =
        socket(meshes[MissilePlatform], power_inputs, geometry.missile_platform_power_socket);

    for (auto const& slot : config->capital_ships.fighter_spawn_slots_relative_transforms) {
        geometry.fighter_launch_slots.push_back(attachment(slot));
    }
    auto const* gun{config->fighters.mesh->FindSocket(TEXT("Gun"))};
    if (!IsValid(gun)) {
        return ioj::err<Result>(TEXT("The fighter mesh is missing its Gun socket."));
    }
    geometry.fighter_fire_point_distance = static_cast<float>(gun->RelativeLocation.Size());
    geometry.turret_fire_point = Vector3f{config->turrets.fire_point_offset.GetLocation()};
    for (auto const& point : config->tube_spinners.fire_point_offsets) {
        geometry.spinner_fire_points.push_back(attachment(point));
    }

    using Sockets = ATestSpaceShip::Sockets;
    for (auto const player_socket : {Sockets::left, Sockets::middle, Sockets::right}) {
        if (!mesh->DoesSocketExist(player_socket)) {
            return ioj::err<Result>(
                FString::Printf(TEXT("Missing player socket %s."), *player_socket.ToString()));
        }
    }
    geometry.player_body = attachment(mesh->GetRelativeTransform());
    geometry.player_left_socket =
        attachment(mesh->GetSocketTransform(Sockets::left, RTS_Component));
    geometry.player_middle_socket =
        attachment(mesh->GetSocketTransform(Sockets::middle, RTS_Component));
    geometry.player_right_socket =
        attachment(mesh->GetSocketTransform(Sockets::right, RTS_Component));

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
