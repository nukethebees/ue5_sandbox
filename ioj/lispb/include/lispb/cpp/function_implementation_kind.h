#pragma once

#include <cstdint>

namespace lispb::cpp {

enum class FunctionImplementationKind : std::uint8_t { none, body, defaulted, deleted };

}
