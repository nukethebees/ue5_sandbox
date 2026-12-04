#include "SpaceGame/defences/turrets/TestStaticTurretsProxy.h"

#include <SpaceGame/editor/SchemePreviewSettings.h>
#include <SpaceGamePresentation/entities/TestTeamConversion.h>
#include <SpaceGamePresentation/presentation/TeamColours.h>
#include "SpaceGameSimulation/support/logging/SandboxLogCategories.h"

#include <SandboxCoreEngine/actor_utils.h>

#include <Components/ArrowComponent.h>
#include <Components/CapsuleComponent.h>
#include <Components/SceneComponent.h>
#include <Components/SphereComponent.h>
#include <Components/StaticMeshComponent.h>
#include <EngineUtils.h>
#if WITH_EDITOR
#include <ScopedTransaction.h>
#endif

namespace ioj {
ATestStaticTurretsProxy::ATestStaticTurretsProxy()
    : mesh{CreateDefaultSubobject<UStaticMeshComponent>(TEXT("mesh"))}
    , collision{CreateDefaultSubobject<UCapsuleComponent>(TEXT("collision"))}
    , detection{CreateDefaultSubobject<USphereComponent>(TEXT("detection"))}
    , fire_point{CreateDefaultSubobject<UArrowComponent>(TEXT("fire_point"))} {
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("root"));

    mesh->SetupAttachment(RootComponent);
    collision->SetupAttachment(RootComponent);
    detection->SetupAttachment(RootComponent);
    fire_point->SetupAttachment(RootComponent);

    PrimaryActorTick.bCanEverTick = false;
    PrimaryActorTick.bStartWithTickEnabled = false;

    configure_component(*mesh);
    configure_component(*collision);
    configure_component(*detection);
}

void ATestStaticTurretsProxy::OnConstruction(FTransform const& transform) {
    Super::OnConstruction(transform);
    apply_actor_configuration();
}

void ATestStaticTurretsProxy::configure_component(UPrimitiveComponent& component) {
    component.SetCollisionEnabled(ECollisionEnabled::NoCollision);
    component.SetGenerateOverlapEvents(false);
    component.SetCanEverAffectNavigation(false);
    component.SetCastShadow(false);
    component.SetAffectDistanceFieldLighting(false);
}

void ATestStaticTurretsProxy::apply_actor_configuration() {
    if (!IsValid(level_config_asset)) {
        return;
    }
    auto const* actor_config{&level_config_asset->turrets};

    mesh->SetStaticMesh(actor_config->mesh);
    auto const radius{weapon == ETurretWeapon::Beam ? beam_max_distance.Get(preview_beam_distance_)
                                                    : preview_radius_};
    detection->SetSphereRadius(radius);
    detection->SetRelativeLocation(weapon == ETurretWeapon::Beam
                                       ? actor_config->fire_point_offset.GetLocation()
                                       : FVector::ZeroVector);
    fire_point->SetRelativeTransform(actor_config->fire_point_offset);
    detection->SetVisibility(actor_config->show_collision);

#if WITH_EDITOR
    if (auto const* settings{editor::scheme_preview_settings(GetWorld())}; settings && is_valid(team)) {
        auto const colour{team_colour(settings->presentation.team_colours, to_native(team))};
        mesh->SetCustomPrimitiveDataVector3f(0, FVector3f{colour});
    }
#endif
}

#if WITH_EDITOR
void ATestStaticTurretsProxy::apply_asset_configuration() {
    auto const* const config{level_config_asset.Get()};
    if (!IsValid(config)) {
        UE_LOG(LogSandboxLearning,
               Warning,
               TEXT("Cannot apply turret configuration: no authoring resource asset is assigned."));
        return;
    }
    FScopedTransaction const transaction{
        NSLOCTEXT("TurretProxy", "Apply", "Apply turret configuration")};
    Modify();
    mesh->Modify();
    detection->Modify();
    fire_point->Modify();
    apply_actor_configuration();
    MarkPackageDirty();
}
void ATestStaticTurretsProxy::apply_asset_configuration_to_all_instances() {
    auto* const config{level_config_asset.Get()};
    FScopedTransaction const transaction{
        NSLOCTEXT("TurretProxy", "ApplyAll", "Apply configuration to all turrets")};
    for_each_instance(
        *this,
        [config, radius = preview_radius_, beam_radius = preview_beam_distance_](ThisClass& proxy) {
            proxy.Modify();
            proxy.set_level_config_asset(config);
            proxy.set_preview_ranges(radius, beam_radius);
            proxy.apply_asset_configuration();
        });
}

#endif

} // namespace ioj
