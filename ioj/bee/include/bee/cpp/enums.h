#pragma once
#include <ioj/index_span.h>
#include <ioj/virtual_array.h>

#include <bee/cpp/indices.h>
#include <bee/cpp/syntax.h>
#include <bee/indices.h>

namespace bee::cpp::ir {

struct Enums {
    ioj::VirtualArray<StringId> name;
    ioj::VirtualArray<CppTypeId> underlying_type;
    ioj::VirtualArray<ioj::IndexSpan> values;

    ioj::VirtualArray<StringId> enumerator_name;
    ioj::VirtualArray<Syntax> enumerator_initializer;
};

} // namespace bee::cpp::ir
