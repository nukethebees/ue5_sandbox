#pragma once

#include <Components/InstancedStaticMeshComponent.h>
#include <Misc/Optional.h>

namespace ioj::batch {
struct FIsmcConfig {
    UStaticMesh* mesh{nullptr};
    UMaterialInterface* material{nullptr};
    TOptional<int32> num_custom_data_floats{NullOpt};
};

void set_static_mesh(UInstancedStaticMeshComponent& instances, UStaticMesh* mesh);
SPACEGAMEPRESENTATION_API void configure_ismc(UInstancedStaticMeshComponent& instances,
                                              FIsmcConfig const& config);

}
