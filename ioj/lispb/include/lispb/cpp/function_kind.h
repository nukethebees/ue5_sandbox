#pragma once

#include <cstdint>

namespace lispb::cpp {

enum class FunctionKind : std::uint8_t { ordinary, constructor, explicit_constructor, destructor };

}
