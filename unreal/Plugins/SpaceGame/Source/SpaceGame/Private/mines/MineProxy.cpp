#include <SpaceGame/mines/MineProxy.h>

#include <SpaceGame/simulation/SpaceGameLevelConfig.h>
#include <SpaceGameSimulation/support/logging/SandboxLogCategories.h>

#include <Components/InstancedStaticMeshComponent.h>
#include <Engine/StaticMesh.h>

namespace ioj {
AMineProxy::AMineProxy() {
    preview = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("MinePreview"));
    SetRootComponent(preview);
    preview->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    preview->SetGenerateOverlapEvents(false);
    preview->SetCanEverAffectNavigation(false);
    preview->SetHiddenInGame(true);
#if WITH_EDITORONLY_DATA
    bIsEditorOnlyActor = true;
#endif
}

void AMineProxy::OnConstruction(FTransform const& transform) {
    Super::OnConstruction(transform);
    preview->ClearInstances();
    auto const* config{s7_level_config::load_canonical()};
    if (!IsValid(config) || !IsValid(config->mine_mesh)) {
        preview->SetStaticMesh(nullptr);
        UE_LOG(LogSandbox, Warning, TEXT("Mine preview requires the shared mine mesh."));
        return;
    }
    preview->SetStaticMesh(config->mine_mesh);
    if (!IsA<AMinefieldProxy>()) {
        preview->AddInstance(FTransform{GetActorLocation()}, true);
    }
}
}
