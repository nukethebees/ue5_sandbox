#include "SpaceGamePresentation/presentation/WorldEntityMeshes.h"

#include <Engine/StaticMesh.h>

namespace ioj {
UStaticMesh* FWorldEntityMeshes::mesh(EWorldMesh slot) const {
    switch (slot) {
        case EWorldMesh::Mine:
            return mine;
        case EWorldMesh::Asteroid:
            return asteroid;
        case EWorldMesh::ResourceDeposit:
            return resource_deposit ? resource_deposit : asteroid;
        case EWorldMesh::Generator:
            return generator;
        case EWorldMesh::Relay:
            return relay;
        case EWorldMesh::PointsFactory:
            return points_factory;
        case EWorldMesh::Consumer:
            return consumer;
        case EWorldMesh::Producer:
            return producer;
        case EWorldMesh::Transport:
            return transport;
        case EWorldMesh::MissilePlatform:
            return missile_platform;
        case EWorldMesh::Missile:
            return missile;
        case EWorldMesh::Count:
            break;
    }
    checkNoEntry();
    return nullptr;
}
}
