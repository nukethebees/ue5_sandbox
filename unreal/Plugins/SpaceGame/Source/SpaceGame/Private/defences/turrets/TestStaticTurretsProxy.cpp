#include "SpaceGame/defences/turrets/TestStaticTurretsProxy.h"

#include "SpaceGameSimulation/support/logging/SandboxLogCategories.h"
#include <SpaceGame/editor/SchemePreviewSettings.h>
#include <SpaceGamePresentation/entities/TeamColours.h>
#include <SpaceGamePresentation/entities/TestTeamConversion.h>
#include <SpaceGamePresentation/presentation/TeamColours.h>

#include <SandboxCoreEngine/actor_utils.h>

#include <Components/ArrowComponent.h>
#include <Components/CapsuleComponent.h>
#include <Components/SceneComponent.h>
#include <Components/SphereComponent.h>
#include <Components/StaticMeshComponent.h>
#include <Engine/World.h>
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
    refresh_preview();
}

void ATestStaticTurretsProxy::configure_component(UPrimitiveComponent& component) {
    component.SetCollisionEnabled(ECollisionEnabled::NoCollision);
    component.SetGenerateOverlapEvents(false);
    component.SetCanEverAffectNavigation(false);
    component.SetCastShadow(false);
    component.SetAffectDistanceFieldLighting(false);
}

void ATestStaticTurretsProxy::refresh_preview() {
    auto const* resources{level_config_asset ? level_config_asset.Get()
                                             : s7_level_config::load_canonical()};
    if (!IsValid(resources)) {
        UE_LOG(LogSandbox, Warning, TEXT("Turret preview requires the shared level asset."));
        return;
    }
    auto const& turret{resources->turrets};

    mesh->SetStaticMesh(turret.mesh);
    fire_point->SetRelativeTransform(turret.fire_point_offset);
    detection->SetRelativeLocation(weapon == ETurretWeapon::Beam
                                       ? turret.fire_point_offset.GetLocation()
                                       : FVector::ZeroVector);

#if WITH_EDITOR
    if (auto const* settings{editor::scheme_preview_settings(GetWorld())}) {
        auto const& ranges{settings->turrets};
        auto const radius{weapon == ETurretWeapon::Beam
                              ? script_preview_range_.Get(ranges.beam_max_distance.get())
                              : ranges.detection_radius};
        detection->SetSphereRadius(radius);
        detection->SetVisibility(settings->presentation.turrets.bit_options.show_collision());
        if (is_valid(team)) {
            auto const colour{team_colour(settings->presentation.team_colours, to_native(team))};
            mesh->SetCustomPrimitiveDataVector3f(0, FVector3f{colour});
        }
    }
#endif
}

#if WITH_EDITOR
void ATestStaticTurretsProxy::PostRegisterAllComponents() {
    Super::PostRegisterAllComponents();
    if (HasAnyFlags(RF_WasLoaded) && GetWorld()->WorldType == EWorldType::Editor) {
        refresh_preview();
    }
}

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
    refresh_preview();
    MarkPackageDirty();
}
void ATestStaticTurretsProxy::apply_asset_configuration_to_all_instances() {
    auto* const config{level_config_asset.Get()};
    FScopedTransaction const transaction{
        NSLOCTEXT("TurretProxy", "ApplyAll", "Apply configuration to all turrets")};
    for_each_instance(*this, [config](ThisClass& proxy) {
        proxy.Modify();
        proxy.set_level_config_asset(config);
        proxy.apply_asset_configuration();
    });
}

#endif

} // namespace ioj
