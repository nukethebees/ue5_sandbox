#pragma once

#include <type_traits>

namespace ioj {
template <typename T>
concept SoaColumn = std::is_trivially_copyable_v<T> && std::is_trivially_copy_constructible_v<T> &&
                    std::is_trivially_copy_assignable_v<T> && std::is_trivially_destructible_v<T>;
}
