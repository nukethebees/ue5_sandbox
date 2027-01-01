#pragma once

#include <cstdint>

namespace bee::cpp {

enum class FunctionExceptionKind : std::uint8_t { potentially_throwing, noexcept_ };

}
