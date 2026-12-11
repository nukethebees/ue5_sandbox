#include "SpaceGame/ships/fighter/TestFighterProxy.h"

#include <SpaceGame/editor/SchemePreviewSettings.h>
#include <SpaceGame/simulation/SpaceGameLevelConfig.h>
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

void ATestFighterProxy::set_preview_palette(FTeamColours const& colours) {
    preview_colours_ = colours;
    refresh_preview();
}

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

    if (!is_valid(team)) {
        UE_LOG(LogSandbox, Warning, TEXT("Fighter preview has an invalid team."));
        return;
    }

    auto const colour{preview_colours_[team]};
    float const rgb[]{colour.R, colour.G, colour.B};
    mesh->SetCustomData(0, rgb, true);
#if WITH_EDITOR
    if (auto const* settings{editor::scheme_preview_settings(GetWorld())}) {
        refresh_range_previews(*settings, colour);
    }
#endif
}
}
