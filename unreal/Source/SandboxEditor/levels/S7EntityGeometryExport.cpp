#include "SandboxEditor/levels/S7EntityGeometryExport.h"

#include <ioj/expected.h>
#include <ioj/levels/authoring/game_configuration.h>
#include <ioj/levels/authoring/level_definition_writer.h>
#include <ioj/paths.h>
#include <ioj/settings/settings.h>
#include <ioj/sim/levels/level_validation.h>
#include <SpaceGame/ships/player/TestSpaceShip.h>
#include <SpaceGame/simulation/LevelCollisionHost.h>
#include <SpaceGame/simulation/SpaceGameLevelConfig.h>

#include <SandboxCore/editor_paths.h>
#include <SandboxCore/PathConversion.h>
#include <SandboxCoreEngine/strings.h>
#include <SandboxCoreEngine/TransformConversion.h>

#include <Algo/AllOf.h>
#include <Components/StaticMeshComponent.h>
#include <Engine/StaticMesh.h>
#include <Engine/StaticMeshSocket.h>
#include <HAL/FileManager.h>
#include <HAL/IConsoleManager.h>
#include <Misc/FileHelper.h>
#include <Misc/Paths.h>

namespace ioj::editor {
auto extract_launch_points(UStaticMesh const& mesh, FString const& pattern)
    -> S7AuthoringResult<std::vector<settings::FighterLaunchPoint>> {
    using Result = S7AuthoringResult<std::vector<settings::FighterLaunchPoint>>;
    std::vector<settings::FighterLaunchPoint> points;
    if (pattern.IsEmpty()) {
        return points;
    }

    FString prefix;
    FString suffix;
    if (!pattern.Split(TEXT("%d"), &prefix, &suffix, ESearchCase::CaseSensitive) ||
        prefix.Contains(TEXT("%")) || suffix.Contains(TEXT("%"))) {
        return ioj::err<Result>(
            FString::Printf(TEXT("Invalid launch-point pattern '%s' for %s. Expected one %%d."),
                            *pattern,
                            *mesh.GetPathName()));
    }

    struct FIndexedSocket {
        FString digits;
        UStaticMeshSocket const* socket;
    };
    TArray<FIndexedSocket> matches;
    for (auto const& socket : mesh.Sockets) {
        if (!IsValid(socket)) {
            continue;
        }
        auto const name{socket->SocketName.ToString()};
        if ((!prefix.IsEmpty() && !name.StartsWith(prefix, ESearchCase::CaseSensitive)) ||
            (!suffix.IsEmpty() && !name.EndsWith(suffix, ESearchCase::CaseSensitive))) {
            continue;
        }

        auto const length{name.Len() - prefix.Len() - suffix.Len()};
        if (length <= 0) {
            continue;
        }
        auto digits{name.Mid(prefix.Len(), length)};
        if ((length > 1 && digits[0] == TEXT('0')) ||
            !Algo::AllOf(digits, [](TCHAR c) { return c >= TEXT('0') && c <= TEXT('9'); })) {
            continue;
        }
        matches.Add({MoveTemp(digits), socket.Get()});
    }

    if (matches.Num() > MAX_uint16) {
        return ioj::err<Result>(FString::Printf(
            TEXT("%s has more than 65535 sockets matching '%s'."), *mesh.GetPathName(), *pattern));
    }
    if (matches.IsEmpty()) {
        return ioj::err<Result>(FString::Printf(
            TEXT("%s has no sockets matching '%s'."), *mesh.GetPathName(), *pattern));
    }
    matches.Sort([](FIndexedSocket const& left, FIndexedSocket const& right) {
        if (left.digits.Len() != right.digits.Len()) {
            return left.digits.Len() < right.digits.Len();
        }
        return left.digits < right.digits;
    });

    points.reserve(matches.Num());
    for (auto const& match : matches) {
        points.push_back({Vector3f{match.socket->RelativeLocation},
                          Vector3f{match.socket->RelativeRotation.Vector()}});
    }
    return points;
}

auto entity_geometry_path() -> FString {
    return to_unreal_path(paths::entity_geometry(*level_scripts_directory()));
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
    meshes[Turret] = config->turrets.mesh;
    meshes[Missile] = config->missile_mesh;
    meshes[Mine] = config->mine_mesh;
    for (auto const type : EnumTraits<sim::EntityType>::values) {
        if (!IsValid(meshes[type])) {
            return ioj::err<Result>(FString::Printf(TEXT("Missing collision mesh for %s."),
                                                    *to_fstring(to_serialized_string(type))));
        }
    }
    auto const bounds{FLevelCollisionHost::extract_entity_bounds(meshes)};
    if (!bounds) {
        return ioj::err<Result>(bounds.error().format());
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
    geometry.turret = box(Turret);
    geometry.missile = box(Missile);
    geometry.mine = box(Mine);

    auto definitions{levels::authoring::read_entity_definitions(*level_scripts_directory())};
    if (!definitions) {
        return ioj::err<Result>(to_fstring(definitions.error()));
    }
    settings.entity_definitions = std::move(*definitions);
    auto points{extract_launch_points(
        *config->capital_ships.mesh,
        to_fstring(settings.entity_definitions.capital_ship.launch_point_pattern))};
    if (!points) {
        return ioj::err<Result>(MoveTemp(points.error()));
    }
    geometry.fighter_launch_points = std::move(*points);

    auto const* gun{config->fighters.mesh->FindSocket(TEXT("Gun"))};
    if (!IsValid(gun)) {
        return ioj::err<Result>(TEXT("The fighter mesh is missing its Gun socket."));
    }
    geometry.fighter_fire_point_distance = static_cast<float>(gun->RelativeLocation.Size());

    using Sockets = ATestSpaceShip::Sockets;
    for (auto const socket : {Sockets::left, Sockets::middle, Sockets::right}) {
        if (!mesh->DoesSocketExist(socket)) {
            return ioj::err<Result>(
                FString::Printf(TEXT("Missing player socket %s."), *socket.ToString()));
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
