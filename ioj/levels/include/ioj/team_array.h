#pragma once

#include <ioj/enum_array.h>
#include <ioj/levels/team.h>

#include <cstdint>

namespace ioj {
using TeamCount = std::uint8_t;

template <typename T>
using TeamArray = EnumArray<T, Team>;
}
