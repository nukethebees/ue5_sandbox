#include "SpaceGame/editor/RangePreview.h"

#if WITH_EDITORONLY_DATA
#if WITH_EDITOR
#include <SpaceGameSimulation/support/logging/SandboxLogCategories.h>
#endif

#include <Components/StaticMeshComponent.h>
#include <Engine/CollisionProfile.h>
#include <Engine/StaticMesh.h>
#include <Materials/MaterialInterface.h>
#include <UObject/ConstructorHelpers.h>

#if WITH_EDITOR
#include <Materials/MaterialInstanceDynamic.h>
#include <Math/Color.h>
#include <Math/Vector.h>
#endif

namespace ioj::editor {
void configure_range_preview(UStaticMeshComponent& sphere) {
    static ConstructorHelpers::FObjectFinder<UStaticMesh> const mesh{
        TEXT("/Engine/BasicShapes/Sphere.Sphere")};
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> const material{
        TEXT("/Engine/EngineDebugMaterials/M_SimpleUnlitTranslucent.M_SimpleUnlitTranslucent")};
    sphere.SetStaticMesh(mesh.Object);
    sphere.SetMaterial(0, material.Object);

    sphere.SetIsVisualizationComponent(true);
    sphere.SetUsingAbsoluteScale(true);
    sphere.SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
    sphere.SetGenerateOverlapEvents(false);
    sphere.SetCanEverAffectNavigation(false);
    sphere.SetCastShadow(false);
    sphere.SetAffectDistanceFieldLighting(false);
    sphere.bSelectable = false;
    sphere.bWantsEditorEffects = false;
    sphere.SetIgnoreBoundsForEditorFocus(true);
    sphere.SetHiddenInGame(true);
    sphere.SetVisibility(false);
}

#if WITH_EDITOR
void update_range_preview(UStaticMeshComponent& sphere,
                          FVector const world_centre,
                          float const radius_cm,
                          FLinearColor team_colour,
                          float const alpha,
                          bool const enabled) {
    if (!enabled || radius_cm <= 0.0f || alpha <= 0.0f) {
        sphere.SetVisibility(false);
        return;
    }

    auto* material{sphere.CreateDynamicMaterialInstance(0)};
    if (!material) {
        UE_LOG(LogSandbox,
               Warning,
               TEXT("Cannot create the range preview material for %s."),
               *sphere.GetPathName());
        sphere.SetVisibility(false);
        return;
    }

    team_colour.A = alpha;
    material->SetVectorParameterValue(TEXT("Color"), team_colour);

    constexpr float basic_sphere_radius_cm{50.0f};
    sphere.SetWorldLocation(world_centre);
    sphere.SetWorldScale3D(FVector{radius_cm / basic_sphere_radius_cm});
    sphere.SetVisibility(true);
}
#endif
}
#endif
