#pragma once

namespace ioj {
#if IOJ_SHIPPING
inline constexpr bool shipping{true};
#else
inline constexpr bool shipping{false};
#endif
}
