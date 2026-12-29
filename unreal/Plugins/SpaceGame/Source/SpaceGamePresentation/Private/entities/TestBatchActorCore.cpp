#include "SpaceGamePresentation/entities/TestBatchActorCore.h"

namespace ioj::batch {
void set_static_mesh(UInstancedStaticMeshComponent& instances, UStaticMesh* mesh) {
    instances.SetMobility(EComponentMobility::Movable);
    instances.SetStaticMesh(mesh);
    check(instances.GetStaticMesh() == mesh);
    instances.SetMobility(EComponentMobility::Static);
}

void configure_ismc(UInstancedStaticMeshComponent& instances, FIsmcConfig const& config) {
    set_static_mesh(instances, config.mesh);

    if (IsValid(config.material)) {
        instances.SetMaterial(0, config.material);
    }

    instances.SetCanEverAffectNavigation(false);
    instances.SetCollisionEnabled(ECollisionEnabled::NoCollision);
    instances.SetGenerateOverlapEvents(false);
    instances.SetCastShadow(false);
    instances.SetAffectDistanceFieldLighting(false);
    instances.SetReceivesDecals(false);
    instances.SetRemoveSwap();

    if (config.num_custom_data_floats.IsSet()) {
        instances.SetNumCustomDataFloats(config.num_custom_data_floats.GetValue());
    }
}

}
