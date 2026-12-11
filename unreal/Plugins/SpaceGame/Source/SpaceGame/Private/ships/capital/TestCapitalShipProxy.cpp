#include "SpaceGame/ships/capital/TestCapitalShipProxy.h"

#include "SpaceGameSimulation/support/logging/SandboxLogCategories.h"
#include <SpaceGame/editor/SchemePreviewSettings.h>
#include <SpaceGamePresentation/entities/TeamColours.h>
#include <SpaceGamePresentation/entities/TestTeamConversion.h>

#include <SandboxCoreEngine/uobject_utils.h>
#include <SandboxCoreEngine/VectorConversion.h>

#include <Components/SceneComponent.h>
#include <Components/StaticMeshComponent.h>
#include <DrawDebugHelpers.h>
#include <Engine/StaticMesh.h>

#if WITH_EDITOR
#include <ioj/sim/levels/fighter_launch_column.h>
#endif

namespace ioj {
ATestCapitalShipProxy::ATestCapitalShipProxy()
    : mesh{CreateDefaultSubobject<UStaticMeshComponent>(TEXT("mesh"))} {
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("root"));

    mesh->SetupAttachment(RootComponent);

    PrimaryActorTick.bCanEverTick = false;
#if WITH_EDITOR
    PrimaryActorTick.bCanEverTick = true;
#endif
    PrimaryActorTick.bStartWithTickEnabled = false;
}

void ATestCapitalShipProxy::OnConstruction(FTransform const& transform) {
    Super::OnConstruction(transform);

    refresh_preview();
}

void ATestCapitalShipProxy::set_preview_palette(FTeamColours const& colours) {
    preview_colours_ = colours;
    refresh_preview();
}

void ATestCapitalShipProxy::refresh_preview() {
    auto const* config{s7_level_config::load_canonical()};
    if (!IsValid(config)) {
        UE_LOG(LogSandbox, Warning, TEXT("Capital preview requires the shared level asset."));
        return;
    }
    auto const* actor_config{&config->capital_ships};

    if (auto const msg{report_invalid_uobject_ptrs({
            SANDBOX_NAMED_UOBJECT_PTR(mesh),
        })}) {
        UE_LOG(LogSandbox,
               Warning,
               TEXT("ATestCapitalShipProxy::OnConstruction Uobject ptrs are invalid: %s"),
               *msg);
        return;
    }

    if (auto const msg{report_invalid_uobject_ptrs({
            SANDBOX_NAMED_UOBJECT_PTR(actor_config->mesh),
        })}) {
        UE_LOG(LogSandbox,
               Warning,
               TEXT("ATestCapitalShipProxy::OnConstruction Uobject ptrs are invalid: %s"),
               *msg);
        return;
    }

    if (!is_valid(team)) {
        UE_LOG(LogSandbox, Warning, TEXT("ATestCapitalShipProxy::OnConstruction Team is invalid"));
        return;
    }

    mesh->SetStaticMesh(actor_config->mesh);

    auto const colour{preview_colours_[team]};
    mesh->SetCustomPrimitiveDataVector3f(0, FVector3f{colour});
}

#if WITH_EDITOR
void ATestCapitalShipProxy::PostRegisterAllComponents() {
    Super::PostRegisterAllComponents();
    auto const* const world{GetWorld()};
    bool const editor_world{IsValid(world) && world->WorldType == EWorldType::Editor};
    SetActorTickEnabled(editor_world);
    if (editor_world && HasAnyFlags(RF_WasLoaded)) {
        refresh_preview();
    }
}

void ATestCapitalShipProxy::Tick(float const delta_seconds) {
    Super::Tick(delta_seconds);
    auto const* const world{GetWorld()};
    if (IsValid(world) && world->WorldType == EWorldType::Editor && IsSelected()) {
        update_spawn_configuration_status();
        if (show_fighter_spawn_preview) {
            draw_fighter_spawn_preview();
        }
    }
}

void ATestCapitalShipProxy::set_preview_settings(settings::Settings const& settings) {
    preview_clearance_ = settings.fighters.avoidance_clearance_buffer;
    preview_bounds_ = sim::make_entity_bounds(settings.entity_geometry);
    preview_launch_points_.clear();
    if (settings.entity_definitions.capital_ship.launch_point_pattern.empty()) {
        preview_launch_count_ = sim::default_column_launch_count;
    } else {
        preview_launch_points_ = settings.entity_geometry.fighter_launch_points;
        preview_launch_count_ = static_cast<uint32>(preview_launch_points_.size());
    }
}

void ATestCapitalShipProxy::update_spawn_configuration_status() {
    spawn_configuration_status =
        FString::Printf(TEXT("Launches up to %u fighters per wave."), preview_launch_count_);
}

void ATestCapitalShipProxy::draw_fighter_spawn_preview(float lifetime) {
    auto* const world{GetWorld()};
    auto const pivot{GetActorLocation()};
    auto const rotation{GetActorRotation()};
    auto const frame{sim::fighter_launch_frame(preview_bounds_,
                                               Vector3f{pivot},
                                               Rotator3f{static_cast<float>(rotation.Pitch),
                                                         static_cast<float>(rotation.Yaw),
                                                         static_cast<float>(rotation.Roll)},
                                               preview_clearance_,
                                               preview_launch_points_.empty())};
    for (uint32 i{}; i < preview_launch_count_; ++i) {
        auto const point{frame.point(preview_launch_points_, i)};
        auto const location{point.position};
        auto const direction{FVector{to_unreal(point.direction)}};
        auto const bounds{sim::collision::make_entity_world_bounds(
            preview_bounds_,
            sim::EntityType::Fighter,
            location,
            to_quaternion(direction_to_rotation(point.direction)))};
        auto const position{FVector{to_unreal(location)}};
        DrawDebugBox(world,
                     FVector{to_unreal((bounds.min + bounds.max) * 0.5f)},
                     FVector{to_unreal((bounds.max - bounds.min) * 0.5f)},
                     FColor::Cyan,
                     false,
                     lifetime);
        DrawDebugDirectionalArrow(
            world, position, position + direction * 600.f, 120.f, FColor::Cyan, false, lifetime);
    }
}

void ATestCapitalShipProxy::diagnose_fighter_spawn_points() {
    draw_fighter_spawn_preview(30.f);
}

#endif

} // namespace ioj
