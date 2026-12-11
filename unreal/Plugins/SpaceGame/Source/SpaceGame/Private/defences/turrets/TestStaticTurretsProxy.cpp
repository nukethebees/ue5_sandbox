#include "SpaceGame/defences/turrets/TestStaticTurretsProxy.h"

#include "SpaceGameSimulation/support/logging/SandboxLogCategories.h"
#include <SpaceGame/editor/RangePreview.h>
#include <SpaceGame/editor/SchemePreviewSettings.h>
#include <SpaceGamePresentation/entities/TeamColours.h>
#include <SpaceGamePresentation/entities/TestTeamConversion.h>
#include <SpaceGamePresentation/presentation/LevelActorSettings.h>

#include <SandboxCoreEngine/actor_utils.h>
#include <SandboxCoreEngine/VectorConversion.h>

#include <Components/ArrowComponent.h>
#include <Components/CapsuleComponent.h>
#include <Components/SceneComponent.h>
#include <Components/StaticMeshComponent.h>
#include <Engine/StaticMesh.h>
#include <Engine/World.h>
#include <EngineUtils.h>
#if WITH_EDITOR
#include <ScopedTransaction.h>
#endif

namespace ioj {
ATestStaticTurretsProxy::ATestStaticTurretsProxy()
    : mesh{CreateDefaultSubobject<UStaticMeshComponent>(TEXT("mesh"))}
    , collision{CreateDefaultSubobject<UCapsuleComponent>(TEXT("collision"))}
    , fire_point{CreateDefaultSubobject<UArrowComponent>(TEXT("fire_point"))} {
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("root"));

    mesh->SetupAttachment(RootComponent);
    collision->SetupAttachment(RootComponent);
    fire_point->SetupAttachment(RootComponent);

    PrimaryActorTick.bCanEverTick = false;
    PrimaryActorTick.bStartWithTickEnabled = false;

    configure_component(*mesh);
    configure_component(*collision);

#if WITH_EDITORONLY_DATA
    auto const create_preview{[this](FName name) {
        auto* const preview{CreateEditorOnlyDefaultSubobject<UStaticMeshComponent>(name)};
        if (preview) {
            preview->SetupAttachment(RootComponent);
            editor::configure_range_preview(*preview);
        }

        return preview;
    }};
    detection_range_preview = create_preview(TEXT("detection_range_preview"));
    weapon_reach_preview = create_preview(TEXT("weapon_reach_preview"));
#endif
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

void ATestStaticTurretsProxy::set_preview_palette(FTeamColours const& colours) {
    preview_colours_ = colours;
    refresh_preview();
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
    static FName const fire_point_socket{TEXT("FirePoint")};
    auto const fire_point_transform{mesh->DoesSocketExist(fire_point_socket)
                                        ? mesh->GetSocketTransform(fire_point_socket, RTS_Actor)
                                        : FTransform{FVector{to_unreal(fire_point_offset_)}}};
    fire_point->SetRelativeTransform(fire_point_transform);
    bool const has_fire_point{IsValid(turret.mesh.Get())};
    fire_point->SetVisibility(has_fire_point);
    if (is_valid(team)) {
        mesh->SetCustomPrimitiveDataVector3f(0, FVector3f{preview_colours_[team]});
    }

#if WITH_EDITOR
    auto const* settings{editor::scheme_preview_settings(GetWorld())};
    if (!settings || !is_valid(team)) {
        return;
    }

    auto const colour{preview_colours_[team]};

    bool const is_beam{weapon == ETurretWeapon::Beam};
    auto const& ranges{settings->turrets};
    auto const origin{GetActorLocation()};
    auto const weapon_reach{is_beam ? script_preview_range_.Get(ranges.beam.max_distance.get())
                                    : ranges.laser.max_distance.get()};

    editor::update_range_preview(*detection_range_preview,
                                 origin,
                                 ranges.detection_radius,
                                 colour,
                                 show_detection_range && !is_beam);
    editor::update_range_preview(*weapon_reach_preview,
                                 fire_point->GetComponentLocation(),
                                 weapon_reach,
                                 colour,
                                 has_fire_point &&
                                     (show_weapon_reach || (is_beam && show_detection_range)));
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
    fire_point->Modify();
    refresh_preview();
    MarkPackageDirty();
}
void ATestStaticTurretsProxy::apply_asset_configuration_to_all_instances() {
    auto* const config{level_config_asset.Get()};
    FScopedTransaction const transaction{
        NSLOCTEXT("TurretProxy", "ApplyAll", "Apply configuration to all turrets")};
    for_each_instance(
        *this, [config, radius = preview_radius_, offset = fire_point_offset_](ThisClass& proxy) {
            proxy.Modify();
            proxy.set_level_config_asset(config);
            proxy.preview_radius_ = radius;
            proxy.fire_point_offset_ = offset;
            proxy.apply_asset_configuration();
        });
}

#endif

} // namespace ioj
