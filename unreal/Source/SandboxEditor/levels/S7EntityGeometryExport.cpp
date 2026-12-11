#include "SandboxEditor/levels/S7EntityGeometryExport.h"

#include "SandboxEditor/logging/SandboxEditorLogCategories.h"
#include <ioj/expected.h>
#include <ioj/levels/authoring/game_configuration.h>
#include <ioj/levels/authoring/level_definition_writer.h>
#include <ioj/paths.h>
#include <ioj/settings/settings.h>
#include <ioj/sim/levels/level_validation.h>
#include <SpaceGame/ships/player/TestSpaceShip.h>
#include <SpaceGame/simulation/LevelCollisionHost.h>
#include <SpaceGame/simulation/SpaceGameLevelConfig.h>
#include <SpaceGamePresentation/presentation/LevelActorSettings.h>
#include <SpaceGamePresentation/presentation/WorldEntityMeshes.h>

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

#include <initializer_list>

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

namespace {
auto read_collision_bounds(USpaceGameLevelConfig const& config, settings::EntityGeometry& geometry)
    -> FString {
    TArray<FString> errors;
    auto read = [&](TCHAR const* role, UStaticMesh const* mesh, settings::MeshBounds& output) {
        auto bounds{FLevelCollisionHost::extract_mesh_bounds(mesh, role)};
        if (bounds) {
            output = *bounds;
        } else {
            errors.Add(MoveTemp(bounds.error()));
        }
    };

    auto const* player{config.classes.player_ship_class.GetDefaultObject()};
    auto const& meshes{config.world_meshes};
    read(
        TEXT("Player ship"), player ? player->get_collision_mesh() : nullptr, geometry.player_ship);
    read(TEXT("Capital ship"), config.capital_ships.mesh, geometry.capital_ship);
    read(TEXT("Fighter"), config.fighters.mesh, geometry.fighter);
    read(TEXT("Repair craft"), config.repair_craft.mesh, geometry.repair_craft);
    read(TEXT("Turret"), config.turrets.mesh, geometry.turret);
    read(TEXT("Mine"), meshes.mine, geometry.mine);
    read(TEXT("Asteroid"), meshes.asteroid, geometry.asteroid);
    read(TEXT("Resource deposit"),
         meshes.mesh(EWorldMesh::ResourceDeposit),
         geometry.resource_deposit);
    read(TEXT("Power generator"), meshes.generator, geometry.generator);
    read(TEXT("Power relay"), meshes.relay, geometry.relay);
    read(TEXT("Points factory"), meshes.points_factory, geometry.points_factory);
    read(TEXT("Resource consumer"), meshes.consumer, geometry.resource_building);
    read(TEXT("Resource producer"), meshes.producer, geometry.resource_producer);
    read(TEXT("Transport"), meshes.transport, geometry.transport);
    read(TEXT("Missile platform"), meshes.missile_platform, geometry.missile_platform);
    read(TEXT("Missile"), meshes.missile, geometry.missile);
    return FString::Join(errors, TEXT("\n"));
}
}

auto check_entity_collision_meshes(USpaceGameLevelConfig const& config) -> FString {
    settings::EntityGeometry geometry;
    return read_collision_bounds(config, geometry);
}

void warn_about_missing_entity_sockets(USpaceGameLevelConfig const& config) {
    for (auto const& missing : entity_sockets::read_mesh_contracts(config, nullptr)) {
        UE_LOG(LogS7LevelAuthoring, Warning, TEXT("Check Scene: %s"), *missing.message);
    }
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
    auto attachment = [](FTransform const& input) -> settings::AttachmentTransform {
        auto const value{to_native(input)};
        return {value.location, value.rotation.components, value.scale};
    };
    settings::Settings settings;
    auto& geometry{settings.entity_geometry};
    if (auto errors{read_collision_bounds(*config, geometry)}; !errors.IsEmpty()) {
        return ioj::err<Result>(MoveTemp(errors));
    }

    for (auto const& missing : entity_sockets::read_mesh_contracts(*config, &geometry)) {
        if (missing.policy == entity_sockets::ExportPolicy::RequireSocket) {
            return ioj::err<Result>(missing.message);
        }
    }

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
