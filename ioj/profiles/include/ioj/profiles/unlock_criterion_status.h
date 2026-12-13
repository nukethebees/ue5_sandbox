#pragma once

#include <ioj/levels/identifiers.h>

namespace ioj::profiles {
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-bool-member"
#endif
struct UnlockCriterionStatus {
    levels::LevelId level_id{};
    bool satisfied{};
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
}
