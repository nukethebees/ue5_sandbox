#pragma once

#include <cstdint>

namespace bee::cpp {

enum class FunctionImplementationKind : std::uint8_t { body, defaulted, deleted };

}
