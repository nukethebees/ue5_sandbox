#pragma once

#include "ioj/enum_traits.h"
#include "ioj/min_max.h"

#include "CoreMinimal.h"

#include <cstddef>

#include "TestTeam.generated.h"
namespace ioj {
UENUM()
enum class ETestTeam : uint8 {
    White = 0,
    Red = 1,
    Green = 2,
    Blue = 3,
    Magenta = 4,
    Yellow = 5,
};

template <>
inline constexpr MinMax<ETestTeam> enum_range<ETestTeam>{ETestTeam::White, ETestTeam::Yellow};

template <>
[[nodiscard]] constexpr auto enum_count<ETestTeam>() noexcept -> std::size_t {
    return 6ULL;
}
} // namespace ioj
