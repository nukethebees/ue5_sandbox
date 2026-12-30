#pragma once
#include <ioj/virtual_array.h>

#include <lispb/cpp/indices.h>
#include <lispb/indices.h>

namespace lispb::cpp::ir {

struct UsingDeclarations {
    ioj::VirtualArray<StringId> name;
    ioj::VirtualArray<CppTypeId> type;
};

} // namespace lispb::cpp::ir
