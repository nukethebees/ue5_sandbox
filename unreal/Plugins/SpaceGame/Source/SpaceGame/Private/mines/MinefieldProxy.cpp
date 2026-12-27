#include <SpaceGame/mines/MineProxy.h>

#include <Components/BoxComponent.h>
#include <Components/ShapeComponent.h>
#include <Components/SphereComponent.h>

#if WITH_EDITOR
#include <SpaceGame/simulation/LevelCollisionHost.h>

#include <SandboxCoreEngine/VectorConversion.h>

#include <Components/InstancedStaticMeshComponent.h>
#include <Engine/StaticMesh.h>
#endif

namespace ioj {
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

void AMinefieldProxy::OnConstruction(FTransform const& transform) {
    Super::OnConstruction(transform);
    box_->SetVisibility(shape == EMinefieldShape::Box);
    sphere_->SetVisibility(shape == EMinefieldShape::Sphere);
    box_->SetBoxExtent(half_extents);
    sphere_->SetSphereRadius(radius);
#if WITH_EDITOR
    placement_error.Reset();
    EntityMeshes meshes{};
    meshes[sim::EntityType::Mine] = preview->GetStaticMesh();
    auto const bounds{extract_entity_bounds(meshes)};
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

auto AMinefieldProxy::definition() const -> levels::Minefield {
    return {Vector3f{GetActorLocation()},
            shape == EMinefieldShape::Box ? levels::MinefieldShape::Box
                                          : levels::MinefieldShape::Sphere,
            Vector3f{half_extents},
            radius,
            static_cast<std::uint32_t>(count)};
}
}
