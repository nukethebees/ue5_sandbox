#pragma once

#include <CoreMinimal.h>

namespace ioj {
struct FLevelId {
    FName value{NAME_None};

    auto operator==(FLevelId const&) const -> bool = default;
};

inline auto GetTypeHash(FLevelId const& id) -> uint32 {
    return GetTypeHash(id.value);
}
}
