#include <SpaceGame/mines/MineProxy.h>

#include <SpaceGame/simulation/SpaceGameLevelConfig.h>
#include <SpaceGameSimulation/support/logging/SandboxLogCategories.h>

#include <SandboxCoreEngine/VectorConversion.h>

#include <Components/BoxComponent.h>
#include <Components/InstancedStaticMeshComponent.h>
#include <Components/SphereComponent.h>
#include <Engine/StaticMesh.h>
#if WITH_EDITOR
#include <SpaceGame/simulation/LevelCollisionHost.h>
#endif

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

AMinefieldProxy::AMinefieldProxy() {
    box_ = CreateDefaultSubobject<UBoxComponent>(TEXT("Box"));
    sphere_ = CreateDefaultSubobject<USphereComponent>(TEXT("Sphere"));
    for (auto* component : {static_cast<UShapeComponent*>(box_.Get()),
                            static_cast<UShapeComponent*>(sphere_.Get())}) {
        component->SetupAttachment(RootComponent);
        component->SetAbsolute(false, true, true);
        component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        component->SetGenerateOverlapEvents(false);
        component->SetCanEverAffectNavigation(false);
    }
}

auto AMinefieldProxy::definition() const -> levels::Minefield {
    return {Vector3f{GetActorLocation()},
            shape == EMinefieldShape::Box ? levels::MinefieldShape::Box
                                          : levels::MinefieldShape::Sphere,
            Vector3f{half_extents},
            radius,
            static_cast<std::uint32_t>(count)};
}

void AMinefieldProxy::OnConstruction(FTransform const& transform) {
    Super::OnConstruction(transform);
    box_->SetVisibility(shape == EMinefieldShape::Box);
    sphere_->SetVisibility(shape == EMinefieldShape::Sphere);
    box_->SetBoxExtent(half_extents);
    sphere_->SetSphereRadius(radius);
#if WITH_EDITOR
    placement_error.Reset();
    FLevelCollisionHost::EntityMeshes meshes{};
    meshes[sim::EntityType::Mine] = preview->GetStaticMesh();
    auto const bounds{FLevelCollisionHost::extract_entity_bounds(meshes)};
    if (!bounds || !preview->GetStaticMesh()) {
        placement_error = TEXT("Mine mesh with simple collision required.");
        return;
    }
    auto const positions{levels::minefield_positions(
        definition(),
        {bounds->centre(sim::EntityType::Mine), bounds->half_extents(sim::EntityType::Mine)})};
    TArray<FTransform> instances;
    instances.Reserve(static_cast<int32>(positions.size()));
    for (auto const position : positions) {
        instances.Emplace(FVector{to_unreal(position)});
    }
    preview->AddInstances(instances, false, true, false);
    if (instances.Num() != count) {
        placement_error =
            FString::Printf(TEXT("Requested %d mines, only %d fit."), count, instances.Num());
    }
#endif
}
}
