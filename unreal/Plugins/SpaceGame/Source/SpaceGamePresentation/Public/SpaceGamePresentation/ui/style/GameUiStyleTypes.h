#pragma once

#include "ioj/enum_traits.h"
#include "ioj/min_max.h"

#include "CoreMinimal.h"

#include <cstddef>

#include "GameUiStyleTypes.generated.h"

namespace ioj {
UENUM()
enum class EGameTextStyle : uint8 {
    Body,
    BodySecondary UMETA(DisplayName = "Body Secondary"),
    Caption,
    Heading1 UMETA(DisplayName = "Heading 1"),
    Heading2 UMETA(DisplayName = "Heading 2"),
    Heading3 UMETA(DisplayName = "Heading 3"),
    Warning,
    HudPrimary UMETA(DisplayName = "HUD Primary"),
    HudSecondary UMETA(DisplayName = "HUD Secondary"),
    Disabled,
};

template <>
inline constexpr MinMax<EGameTextStyle> enum_range<EGameTextStyle>{EGameTextStyle::Body,
                                                                   EGameTextStyle::Disabled};

UENUM()
enum class EGameButtonStyle : uint8 {
    Primary,
    Secondary,
};

template <>
inline constexpr MinMax<EGameButtonStyle> enum_range<EGameButtonStyle>{EGameButtonStyle::Primary,
                                                                       EGameButtonStyle::Secondary};

UENUM()
enum class EGameUiIcon : uint8 {
    Hive,
    Video,
    Gameplay,
    Audio,
    Controls,
    Accessibility,
    System,
    LevelIncomplete,
    LevelComplete,
};

template <>
inline constexpr MinMax<EGameUiIcon> enum_range<EGameUiIcon>{EGameUiIcon::Hive,
                                                             EGameUiIcon::LevelComplete};

template <>
[[nodiscard]] constexpr auto enum_count<EGameTextStyle>() noexcept -> std::size_t {
    return 10ULL;
}

template <>
[[nodiscard]] constexpr auto enum_count<EGameButtonStyle>() noexcept -> std::size_t {
    return 2ULL;
}

template <>
[[nodiscard]] constexpr auto enum_count<EGameUiIcon>() noexcept -> std::size_t {
    return 9ULL;
}

} // namespace ioj
