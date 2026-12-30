#pragma once

#include <ioj/virtual_array.h>

#include <lispb/cpp/indices.h>
#include <lispb/cpp/syntax.h>
#include <lispb/cpp/variable_flags.h>
#include <lispb/indices.h>

#include <optional>

namespace lispb::cpp::ir {

struct Variables {
    ioj::VirtualArray<CppTypeId> type;
    ioj::VirtualArray<Syntax> name;
    ioj::VirtualArray<std::optional<Syntax>> initializer;
    ioj::VirtualArray<VariableFlags> flags;
};

} // namespace lispb::cpp::ir
