#pragma once

#include <ioj/math_types.h>

namespace ioj {
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-bool-member"
#endif
struct LinearTravelState {
    Vector3d start{};
    Vector3d end{};
    double pause_remaining{};
    bool towards_end{true};
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
}
