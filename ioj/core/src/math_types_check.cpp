#include <ioj/math_types.h>
#include <ioj/quaternion.h>
#include <ioj/rigid_transform3f.h>
#include <ioj/vector.h>

#include <type_traits>

namespace ioj {

static_assert(sizeof(Vector3f) == sizeof(float) * 3);
static_assert(alignof(Vector3f) == alignof(float));
static_assert(std::is_trivially_copyable_v<Vector3f>);
static_assert(std::is_standard_layout_v<Vector3f>);
static_assert(sizeof(Quaternion4f) == 16 && alignof(Quaternion4f) == 16);
static_assert(sizeof(RigidTransform3f) == 32 && alignof(RigidTransform3f) == 16);

}
