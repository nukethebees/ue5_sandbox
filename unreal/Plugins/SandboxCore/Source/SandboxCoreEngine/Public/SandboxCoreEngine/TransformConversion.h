#pragma once

#include <ioj/transform3f.h>
#include <ioj/vector_value_math.h>

#include <SandboxCoreEngine/VectorConversion.h>

#include <CoreMinimal.h>

namespace ioj {
inline auto to_native(FTransform const& value) -> ::ioj::Transform3f {
    return {Quaternion4f{value.GetRotation()},
            Vector3f{value.GetLocation()},
            Vector3f{value.GetScale3D()}};
}
inline auto to_unreal(Transform3f const& value) -> FTransform {
    return {FQuat{value.rotation.x(), value.rotation.y(), value.rotation.z(), value.rotation.w()},
            FVector{to_unreal(value.location)},
            FVector{to_unreal(value.scale)}};
}
}
