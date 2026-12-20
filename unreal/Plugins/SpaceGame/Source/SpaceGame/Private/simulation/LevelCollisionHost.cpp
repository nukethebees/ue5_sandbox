#include "SpaceGame/simulation/LevelCollisionHost.h"

#if WITH_EDITOR
#include <ioj/expected.h>
#include <ioj/sim/entities/entity_type.h>

#include <SandboxCoreEngine/strings.h>

#include <Engine/EngineTypes.h>
#include <Engine/StaticMesh.h>
#include <Math/Transform.h>
#include <PhysicsEngine/AggregateGeom.h>
#include <PhysicsEngine/BodySetup.h>

namespace ioj {
namespace {
using EntityAABBs = sim::EntityAABBs;

auto get_aabb(FKAggregateGeom const& geometry) -> FBox {
    FBox aabb{ForceInit};

    for (auto const& collision_sphere : geometry.SphereElems) {
        if (!CollisionEnabledHasQuery(collision_sphere.GetCollisionEnabled())) {
            continue;
        }

        auto const scaled_sphere{
            collision_sphere.GetFinalScaled(FVector::OneVector, FTransform::Identity)};
        auto const centre{scaled_sphere.Center};
        auto const extent{FVector{scaled_sphere.Radius}};
        aabb += FBox{centre - extent, centre + extent};
    }

    for (auto const& collision_box : geometry.BoxElems) {
        if (!CollisionEnabledHasQuery(collision_box.GetCollisionEnabled())) {
            continue;
        }

        auto scaled_box{collision_box.GetFinalScaled(FVector::OneVector, FTransform::Identity)};
        auto box_transform{scaled_box.GetTransform()};
        box_transform.SetScale3D(FVector::OneVector);
        scaled_box.SetTransform(box_transform);
        aabb += scaled_box.CalcAABB(FTransform::Identity, 1.f);
    }

    for (auto const& collision_capsule : geometry.SphylElems) {
        if (!CollisionEnabledHasQuery(collision_capsule.GetCollisionEnabled())) {
            continue;
        }

        auto const scaled_capsule{
            collision_capsule.GetFinalScaled(FVector::OneVector, FTransform::Identity)};
        aabb += scaled_capsule.CalcAABB(FTransform::Identity, 1.f);
    }

    for (auto const& collision_convex : geometry.ConvexElems) {
        if (!CollisionEnabledHasQuery(collision_convex.GetCollisionEnabled())) {
            continue;
        }

        aabb += collision_convex.CalcAABB(FTransform::Identity, FVector::OneVector);
    }

    return aabb;
}

auto get_aabb(UStaticMesh const& mesh) -> FBox {
    auto const* body_setup{mesh.GetBodySetup()};
    if (body_setup == nullptr) {
        UE_LOG(LogTemp,
               Error,
               TEXT("Cannot extract collision AABB from static mesh %s: mesh has no body setup"),
               *mesh.GetName());
        return FBox{ForceInit};
    }

    return get_aabb(body_setup->AggGeom);
}

void clear_aabb(EntityAABBs& aabbs, sim::EntityType const type) {
    aabbs.set_centre(type, Vector3f{0.f, 0.f, 0.f});
    aabbs.set_half_extents(type, Vector3f{0.f, 0.f, 0.f});
}

void set_mesh_aabb(EntityAABBs& aabbs,
                   sim::EntityType const type,
                   TCHAR const* const entity_name,
                   UStaticMesh const* const mesh,
                   FLevelStartErrors& errors) {
    clear_aabb(aabbs, type);

    if (!IsValid(mesh)) {
        return;
    }

    auto const aabb{get_aabb(*mesh)};
    if (!aabb.IsValid) {
        errors.add(FString::Printf(
            TEXT("Cannot initialise collision bounds for %s: mesh %s has no query-enabled "
                 "simple collision geometry"),
            entity_name,
            *mesh->GetName()));
        return;
    }

    FVector3f const centre{aabb.GetCenter()};
    FVector3f const half_extents{aabb.GetExtent()};

    aabbs.set_centre(type, Vector3f{centre.X, centre.Y, centre.Z});
    aabbs.set_half_extents(type, Vector3f{half_extents.X, half_extents.Y, half_extents.Z});
}
}

auto FLevelCollisionHost::extract_entity_bounds(EntityMeshes const& meshes)
    -> FEntityBoundsExtractionResult {
    auto result{ioj::ok<FEntityBoundsExtractionResult>()};
    auto& bounds{result.value()};
    FLevelStartErrors errors;
    for (auto const entity_type : EnumTraits<sim::EntityType>::values) {
        auto const entity_name{to_fstring(sim::to_string(entity_type))};
        set_mesh_aabb(bounds, entity_type, *entity_name, meshes[entity_type], errors);
    }
    if (errors.has_errors()) {
        return ioj::err<FEntityBoundsExtractionResult>(MoveTemp(errors));
    }
    return result;
}
}
#endif
