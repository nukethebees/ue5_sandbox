#pragma once

#include <Components/InstancedStaticMeshComponent.h>
#include <Misc/Optional.h>

namespace ioj::batch {
struct FIsmcConfig {
    EComponentMobility::Type mobility{EComponentMobility::Static};
    UStaticMesh* mesh{nullptr};
    UMaterialInterface* material{nullptr};
    TOptional<int32> num_custom_data_floats{NullOpt};
};

SPACEGAMEPRESENTATION_API void configure_ismc(UInstancedStaticMeshComponent& instances,
                                              FIsmcConfig const& config);

}
