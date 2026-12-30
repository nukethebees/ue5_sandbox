#pragma once

#include <ioj/virtual_array.h>

#include <lispb/cpp/syntax.h>

#include <optional>

namespace lispb::cpp::ir {

struct Returns {
    ioj::VirtualArray<std::optional<Syntax>> expr;
};

} // namespace lispb::cpp::ir
