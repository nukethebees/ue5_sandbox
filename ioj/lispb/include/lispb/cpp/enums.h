#pragma once
#include <ioj/index_span.h>
#include <ioj/virtual_array.h>

#include <lispb/cpp/indices.h>
#include <lispb/cpp/syntax.h>
#include <lispb/indices.h>

namespace lispb::cpp::ir {

struct Enums {
    ioj::VirtualArray<StringId> name;
    ioj::VirtualArray<CppTypeId> underlying_type;
    ioj::VirtualArray<ioj::IndexSpan> values;

    ioj::VirtualArray<StringId> enumerator_name;
    ioj::VirtualArray<Syntax> enumerator_initializer;
};

} // namespace lispb::cpp::ir
