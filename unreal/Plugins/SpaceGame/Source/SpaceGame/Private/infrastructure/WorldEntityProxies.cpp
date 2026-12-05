#include "SpaceGame/infrastructure/WorldEntityProxies.h"

#include <SpaceGame/simulation/SpaceGameLevelConfig.h>

#include <Engine/StaticMesh.h>
#include <UObject/UnrealType.h>

namespace ioj {
auto AMineProxy::preview_mesh(USpaceGameLevelConfig const& config) const -> UStaticMesh* {
    return config.world_meshes.mine;
}

#if WITH_EDITOR
bool AMineProxy::CanEditChange(FProperty const* property) const {
    return Super::CanEditChange(property) && property->GetFName() != TEXT("team");
}
#endif

auto AAsteroidProxy::preview_mesh(USpaceGameLevelConfig const& config) const -> UStaticMesh* {
    return config.world_meshes.asteroid;
}

#if WITH_EDITOR
bool AAsteroidProxy::CanEditChange(FProperty const* property) const {
    return Super::CanEditChange(property) && property->GetFName() != TEXT("team");
}
#endif

auto APowerNodeProxy::preview_mesh(USpaceGameLevelConfig const& config) const -> UStaticMesh* {
    return power_node_mode == EPowerNodeMode::Generator ? config.world_meshes.generator
                                                        : config.world_meshes.relay;
}

auto APointsFactoryProxy::preview_mesh(USpaceGameLevelConfig const& config) const -> UStaticMesh* {
    return config.world_meshes.points_factory;
}

auto AResourceBuildingProxy::preview_mesh(USpaceGameLevelConfig const& config) const
    -> UStaticMesh* {
    return resource_building_mode == EResourceBuildingMode::Consumer ? config.world_meshes.consumer
                                                                     : config.world_meshes.producer;
}

auto ATransportProxy::preview_mesh(USpaceGameLevelConfig const& config) const -> UStaticMesh* {
    return config.world_meshes.transport;
}

auto AMissilePlatformProxy::preview_mesh(USpaceGameLevelConfig const& config) const
    -> UStaticMesh* {
    return config.world_meshes.missile_platform;
}

}
