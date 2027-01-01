#pragma once
#include <ioj/virtual_array.h>

#include <bee/cpp/indices.h>
#include <bee/indices.h>

namespace bee::cpp::ir {

struct UsingDeclarations {
    ioj::VirtualArray<StringId> name;
    ioj::VirtualArray<CppTypeId> type;
};

} // namespace bee::cpp::ir
