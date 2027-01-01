#pragma once

#include <ioj/virtual_array.h>

#include <bee/cpp/indices.h>
#include <bee/cpp/syntax.h>
#include <bee/cpp/variable_flags.h>
#include <bee/indices.h>

#include <optional>

namespace bee::cpp::ir {

struct Variables {
    ioj::VirtualArray<CppTypeId> type;
    ioj::VirtualArray<Syntax> name;
    ioj::VirtualArray<std::optional<Syntax>> initializer;
    ioj::VirtualArray<VariableFlags> flags;
};

} // namespace bee::cpp::ir
