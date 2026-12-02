#pragma once

#include "HAL/Platform.h"

#include <initializer_list>

namespace ioj {
struct NamedNum {
    int32 num{};
    TCHAR const* name{};
};

void SANDBOXCORE_API fatal_if_nums_not_equal(std::initializer_list<NamedNum> const values);
}
