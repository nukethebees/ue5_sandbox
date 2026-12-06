#include "SpaceGame/ships/fighter/TestFighterProxy.h"

#include <SpaceGame/editor/SchemePreviewSettings.h>
#include <SpaceGame/simulation/SpaceGameLevelConfig.h>
#include <SpaceGamePresentation/entities/TestTeamConversion.h>
#include <SpaceGamePresentation/presentation/TeamColours.h>
#include <SpaceGameSimulation/support/logging/SandboxLogCategories.h>

#include <Components/InstancedStaticMeshComponent.h>
#include <Engine/StaticMesh.h>
#include <Engine/World.h>

namespace ioj {
ATestFighterProxy::ATestFighterProxy()
    : mesh{CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("FighterMesh"))} {
    SetRootComponent(mesh);
    mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    mesh->SetGenerateOverlapEvents(false);
    mesh->SetCanEverAffectNavigation(false);
    mesh->SetHiddenInGame(true);
#if WITH_EDITORONLY_DATA
    bIsEditorOnlyActor = true;
#endif
}

void ATestFighterProxy::OnConstruction(FTransform const& transform) {
    Super::OnConstruction(transform);
    refresh_preview();
}

#if WITH_EDITOR
void ATestFighterProxy::PostRegisterAllComponents() {
    Super::PostRegisterAllComponents();
    if (HasAnyFlags(RF_WasLoaded) && GetWorld()->WorldType == EWorldType::Editor) {
        refresh_preview();
    }
}
#endif

auto ATestFighterProxy::preview_mesh(USpaceGameLevelConfig const& config) const -> UStaticMesh* {
    return config.fighters.mesh;
}

void ATestFighterProxy::refresh_preview() {
    auto const* config{s7_level_config::load_canonical()};
    if (!IsValid(config)) {
        UE_LOG(LogSandbox, Warning, TEXT("Fighter preview requires the shared level asset."));
        return;
    }

    mesh->SetStaticMesh(preview_mesh(*config));
    mesh->SetNumCustomDataFloats(3);
    if (mesh->GetInstanceCount() == 0) {
        mesh->AddInstance(FTransform::Identity);
    }

#if WITH_EDITOR
    if (auto const* settings{editor::scheme_preview_settings(GetWorld())}) {
        auto const colour{team_colour(settings->presentation.team_colours, to_native(team))};
        float const rgb[]{colour.R, colour.G, colour.B};
        mesh->SetCustomData(0, rgb, false);
        mesh->MarkRenderStateDirty();
        refresh_range_previews(*settings, colour);
    }
#endif
}
}
