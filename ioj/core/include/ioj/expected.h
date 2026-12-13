#pragma once

#include <concepts>
#include <expected>
#include <utility>

namespace ioj {

template <typename T, typename... Args>
    requires std::constructible_from<T, std::in_place_t, Args...>
[[nodiscard]] constexpr T ok(Args&&... args) {
    return T(std::in_place, std::forward<Args>(args)...);
}

template <typename T, typename... Args>
    requires std::constructible_from<T, std::unexpect_t, Args...>
[[nodiscard]] constexpr T err(Args&&... args) {
    return T(std::unexpect, std::forward<Args>(args)...);
}

} // namespace ioj
