#pragma once

#include <cstdint>

namespace lispb::cpp {

enum class FunctionExceptionKind : std::uint8_t { potentially_throwing, noexcept_, conditional };

}
