#pragma once

#include <ioj/rigid_transform3f.h>

#include <SandboxCoreEngine/VectorConversion.h>

#include <CoreMinimal.h>

namespace ioj {
inline auto to_native(FTransform const& value) -> RigidTransform3f {
    // Component-space sockets can differ from unity below native float precision.
    check(Vector3f{value.GetScale3D()} == Vector3f{FVector::OneVector});
    return {Quaternion4f{value.GetRotation()}, Vector3f{value.GetLocation()}};
}

inline auto to_unreal(RigidTransform3f const& value) -> FTransform {
    return {FQuat{value.rotation.x(), value.rotation.y(), value.rotation.z(), value.rotation.w()},
            FVector{to_unreal(value.location)}};
}
}
