#include "SandboxEditor/EntityGeometryExport.h"

#include <ioj/levels/authoring/game_configuration.h>
#include <ioj/levels/authoring/level_definition_writer.h>
#include <ioj/settings/settings.h>
#include <ioj/sim/levels/level_validation.h>
#include <ioj/vector.h>
#include <SpaceGame/ships/player/TestSpaceShip.h>
#include <SpaceGame/simulation/SpaceGameLevelConfig.h>
#include <SpaceGamePresentation/presentation/PlayerPresentation.h>

#include <SandboxCore/editor_paths.h>
#include <SandboxCoreEngine/strings.h>
#include <SandboxCoreEngine/TransformConversion.h>

#include <Algo/AllOf.h>
#include <Components/StaticMeshComponent.h>
#include <Engine/EngineTypes.h>
#include <Engine/StaticMesh.h>
#include <Engine/StaticMeshSocket.h>
#include <HAL/FileManager.h>
#include <Math/Box.h>
#include <Math/Transform.h>
#include <Misc/FileHelper.h>
#include <Misc/Paths.h>
#include <PhysicsEngine/AggregateGeom.h>
#include <PhysicsEngine/BodySetup.h>

#include <utility>

namespace ioj::editor {
namespace {
auto query_collision_bounds(FKAggregateGeom const& geometry) -> FBox {
    FBox aabb{ForceInit};

    for (auto const& collision_sphere : geometry.SphereElems) {
        if (!CollisionEnabledHasQuery(collision_sphere.GetCollisionEnabled())) {
            continue;
        }

        auto const scaled_sphere{
            collision_sphere.GetFinalScaled(FVector::OneVector, FTransform::Identity)};
        auto const centre{scaled_sphere.Center};
        auto const extent{FVector{scaled_sphere.Radius}};
        aabb += FBox{centre - extent, centre + extent};
    }

    for (auto const& collision_box : geometry.BoxElems) {
        if (!CollisionEnabledHasQuery(collision_box.GetCollisionEnabled())) {
            continue;
        }

        auto scaled_box{collision_box.GetFinalScaled(FVector::OneVector, FTransform::Identity)};
        auto box_transform{scaled_box.GetTransform()};
        box_transform.SetScale3D(FVector::OneVector);
        scaled_box.SetTransform(box_transform);
        aabb += scaled_box.CalcAABB(FTransform::Identity, 1.f);
    }

    for (auto const& collision_capsule : geometry.SphylElems) {
        if (!CollisionEnabledHasQuery(collision_capsule.GetCollisionEnabled())) {
            continue;
        }

        auto const scaled_capsule{
            collision_capsule.GetFinalScaled(FVector::OneVector, FTransform::Identity)};
        aabb += scaled_capsule.CalcAABB(FTransform::Identity, 1.f);
    }

    for (auto const& collision_convex : geometry.ConvexElems) {
        if (!CollisionEnabledHasQuery(collision_convex.GetCollisionEnabled())) {
            continue;
        }

        aabb += collision_convex.CalcAABB(FTransform::Identity, FVector::OneVector);
    }

    return aabb;
}

auto extract_bounds(UStaticMesh const* mesh, TCHAR const* entity, settings::MeshBounds& bounds)
    -> std::expected<void, FString> {
    if (!IsValid(mesh)) {
        return std::unexpected{FString::Printf(TEXT("Missing collision mesh for %s."), entity)};
    }

    auto const* body_setup{mesh->GetBodySetup()};
    if (!IsValid(body_setup)) {
        return std::unexpected{
            FString::Printf(TEXT("%s has no body setup."), *mesh->GetPathName())};
    }

    auto const box{query_collision_bounds(body_setup->AggGeom)};
    if (!box.IsValid) {
        return std::unexpected{FString::Printf(
            TEXT("%s has no query-enabled simple collision geometry."), *mesh->GetPathName())};
    }

    bounds = {Vector3f{box.GetCenter()}, Vector3f{box.GetExtent()}};
    return {};
}
}

auto extract_launch_points(UStaticMesh const& mesh, FString const& pattern)
    -> std::expected<std::vector<settings::FighterLaunchPoint>, FString> {
    std::vector<settings::FighterLaunchPoint> points;
    if (pattern.IsEmpty()) {
        return points;
    }

    FString prefix;
    FString suffix;
    if (!pattern.Split(TEXT("%d"), &prefix, &suffix, ESearchCase::CaseSensitive) ||
        prefix.Contains(TEXT("%")) || suffix.Contains(TEXT("%"))) {
        return std::unexpected{
            FString::Printf(TEXT("Invalid launch-point pattern '%s' for %s. Expected one %%d."),
                            *pattern,
                            *mesh.GetPathName())};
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
        return std::unexpected{FString::Printf(
            TEXT("%s has more than 65535 sockets matching '%s'."), *mesh.GetPathName(), *pattern)};
    }

    if (matches.IsEmpty()) {
        return std::unexpected{FString::Printf(
            TEXT("%s has no sockets matching '%s'."), *mesh.GetPathName(), *pattern)};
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

auto export_entity_geometry(FString const& path) -> std::expected<void, FString> {
    auto const* config{s7_level_config::load_canonical()};
    if (!IsValid(config)) {
        return std::unexpected{
            FString::Printf(TEXT("Cannot load %s."), s7_level_config::canonical_object_path)};
    }

    auto const* player{config->player_ship_class.GetDefaultObject()};
    if (!IsValid(player)) {
        return std::unexpected{
            FString::Printf(TEXT("%s has no valid player ship class."), *config->GetPathName())};
    }

    auto const* mesh{player->get_presentation_resources().mesh.Get()};
    if (!mesh) {
        return std::unexpected{FString::Printf(TEXT("%s has no presentation mesh component."),
                                               *player->GetPathName())};
    }

    settings::Settings settings;
    auto& geometry{settings.entity_geometry};
    if (auto result{
            extract_bounds(mesh->GetStaticMesh(), TEXT("player ship"), geometry.player_ship)};
        !result) {
        return result;
    }

    if (auto result{extract_bounds(
            config->capital_ships.mesh, TEXT("capital ship"), geometry.capital_ship)};
        !result) {
        return result;
    }

    if (auto result{extract_bounds(config->fighters.mesh, TEXT("fighter"), geometry.fighter)};
        !result) {
        return result;
    }

    if (auto result{extract_bounds(config->turrets.mesh, TEXT("turret"), geometry.turret)};
        !result) {
        return result;
    }

    if (auto result{extract_bounds(config->missile_mesh, TEXT("missile"), geometry.missile)};
        !result) {
        return result;
    }

    if (auto result{extract_bounds(config->mine_mesh, TEXT("mine"), geometry.mine)}; !result) {
        return result;
    }

    auto definitions{levels::authoring::read_entity_definitions(*level_scripts_directory())};
    if (!definitions) {
        return std::unexpected{to_fstring(definitions.error())};
    }

    settings.entity_definitions = std::move(*definitions);
    auto points{extract_launch_points(
        *config->capital_ships.mesh,
        to_fstring(settings.entity_definitions.capital_ship.launch_point_pattern))};
    if (!points) {
        return std::unexpected{MoveTemp(points.error())};
    }

    geometry.fighter_launch_points = std::move(*points);

    auto const* gun{config->fighters.mesh->FindSocket(TEXT("Gun"))};
    if (!IsValid(gun)) {
        return std::unexpected{FString{TEXT("The fighter mesh is missing its Gun socket.")}};
    }

    geometry.fighter_fire_point_distance = static_cast<float>(gun->RelativeLocation.Size());

    using Sockets = ATestSpaceShip::Sockets;
    for (auto const socket : {Sockets::left, Sockets::middle, Sockets::right}) {
        if (!mesh->DoesSocketExist(socket)) {
            return std::unexpected{
                FString::Printf(TEXT("Missing player socket %s."), *socket.ToString())};
        }
    }

    auto attachment = [](FTransform const& input) -> settings::AttachmentTransform {
        auto const value{to_native(input)};
        return {value.location, value.rotation.components};
    };
    geometry.player_body = attachment(mesh->GetRelativeTransform());
    geometry.player_left_socket =
        attachment(mesh->GetSocketTransform(Sockets::left, RTS_Component));
    geometry.player_middle_socket =
        attachment(mesh->GetSocketTransform(Sockets::middle, RTS_Component));
    geometry.player_right_socket =
        attachment(mesh->GetSocketTransform(Sockets::right, RTS_Component));

    if (auto valid{sim::validate_entity_geometry(settings)}; !valid) {
        return std::unexpected{to_fstring(valid.error().front())};
    }

    auto const source{to_fstring(levels::authoring::serialize_entity_geometry(geometry))};
    FString existing;
    if (FFileHelper::LoadFileToString(existing, *path) && source == existing) {
        return {};
    }
    auto const temp{FPaths::CreateTempFilename(*FPaths::GetPath(path))};
    if (!FFileHelper::SaveStringToFile(
            source, *temp, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) ||
        !IFileManager::Get().Move(*path, *temp)) {
        IFileManager::Get().Delete(*temp);
        return std::unexpected{FString::Printf(TEXT("Cannot write geometry to %s."), *path)};
    }
    return {};
}
}
