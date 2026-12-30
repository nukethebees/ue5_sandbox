#pragma once

#include <ioj/profiles/unlock_criterion_status.h>
#include <ioj/virtual_array.h>

#include <algorithm>

namespace ioj {
struct UnlockStatus {
    auto unlocked(bool const ignore_prerequisites = false) const -> bool {
        return ignore_prerequisites ||
               std::ranges::all_of(criteria, &UnlockCriterionStatus::satisfied);
    }

    VirtualArray<UnlockCriterionStatus> criteria{};
};
}
