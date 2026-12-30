#pragma once

#include <ioj/virtual_array.h>

#include <lispb/cpp/indices.h>
#include <lispb/indices.h>

namespace lispb::cpp::ir {

struct Parameters {
    ioj::VirtualArray<CppTypeId> type;
    ioj::VirtualArray<StringId> name;
};

} // namespace lispb::cpp::ir
