#pragma once

#include <ioj/virtual_array.h>

#include <bee/cpp/syntax.h>

#include <optional>

namespace bee::cpp::ir {

struct Returns {
    ioj::VirtualArray<std::optional<Syntax>> expr;
};

} // namespace bee::cpp::ir
