#include "SandboxEditor/levels/S7EntityGeometryExport.h"

#include "SandboxEditor/logging/SandboxEditorLogCategories.h"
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
namespace entity_sockets {
struct Socket {
    auto find(UStaticMesh const& mesh) const -> UStaticMeshSocket const* {
        auto const* point{mesh.FindSocket(name)};
        return point || alias.IsNone() ? point : mesh.FindSocket(alias);
    }

    FName name;
    FName alias{};
};

inline Socket const gun{TEXT("Gun")};
inline Socket const power_in{TEXT("PowerIn")};
inline Socket const power_out{TEXT("PowerOut")};
inline Socket const supply_input{TEXT("PowerIn"), TEXT("Power")};
inline Socket const dock{TEXT("Dock")};
inline Socket const fire{TEXT("Fire")};
}

void warn_about_missing_entity_sockets(USpaceGameLevelConfig const& config) {
    using namespace entity_sockets;
    auto check_mesh =
        [](TCHAR const* role, UStaticMesh const* mesh, std::initializer_list<Socket> sockets) {
            if (!IsValid(mesh)) {
                return;
            }

            for (auto const& socket : sockets) {
                if (!socket.find(*mesh)) {
                    auto names{socket.name.ToString()};
                    if (!socket.alias.IsNone()) {
                        names += TEXT(" or ") + socket.alias.ToString();
                    }
                    UE_LOG(LogS7LevelAuthoring,
                           Warning,
                           TEXT("Check Scene: %s mesh %s is missing socket %s."),
                           role,
                           *mesh->GetPathName(),
                           *names);
                }
            }
        };

    if (auto const* player{config.classes.player_ship_class.GetDefaultObject()}) {
        using Sockets = ATestSpaceShip::Sockets;
        check_mesh(TEXT("Player ship"),
                   player->get_collision_mesh(),
                   {{Sockets::left}, {Sockets::middle}, {Sockets::right}});
    }
    check_mesh(TEXT("Fighter"), config.fighters.mesh, {gun});
    check_mesh(TEXT("Turret"), config.turrets.mesh, {supply_input});
    auto const& meshes{config.world_meshes};
    check_mesh(TEXT("Generator"), meshes.generator, {power_in, power_out});
    check_mesh(TEXT("Relay"), meshes.relay, {power_in, power_out});
    check_mesh(TEXT("Points factory"), meshes.points_factory, {supply_input});
    check_mesh(TEXT("Resource consumer"), meshes.consumer, {supply_input, dock});
    check_mesh(TEXT("Resource producer"), meshes.producer, {supply_input, dock});
    check_mesh(TEXT("Missile platform"), meshes.missile_platform, {supply_input, fire});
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

        auto const* input{entity_sockets::power_in.find(*source)};
        auto const* output{entity_sockets::power_out.find(*source)};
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
                          entity_sockets::Socket const& name,
                          settings::AttachmentTransform fallback = {}) {
        if (source) {
            if (auto const* point{name.find(*source)}) {
                return socket_transform(*point);
            }
        }

        return fallback;
    }};
    geometry.turret_power_socket = socket(meshes[Turret], entity_sockets::supply_input);
    geometry.points_factory_power_socket =
        socket(meshes[PointsFactory], entity_sockets::supply_input);
    geometry.resource_building_power_socket =
        socket(meshes[ResourceBuilding], entity_sockets::supply_input);
    geometry.resource_building_dock_socket = socket(meshes[ResourceBuilding], entity_sockets::dock);
    geometry.missile_platform_fire_socket = socket(
        meshes[MissilePlatform], entity_sockets::fire, geometry.missile_platform_fire_socket);
    geometry.missile_platform_power_socket = socket(meshes[MissilePlatform],
                                                    entity_sockets::supply_input,
                                                    geometry.missile_platform_power_socket);

    for (auto const& slot : config->capital_ships.fighter_spawn_slots_relative_transforms) {
        geometry.fighter_launch_slots.push_back(attachment(slot));
    }
    auto const* gun{entity_sockets::gun.find(*config->fighters.mesh)};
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
