#pragma once
#include <ioj/index_span.h>

#include <lispb/cpp/indices.h>
#include <lispb/cpp/syntax.h>
#include <lispb/indices.h>

#include <vector>

namespace lispb::cpp::ir {

struct Enums {
    std::vector<StringId> name;
    std::vector<CppTypeId> underlying_type;
    std::vector<ioj::IndexSpan> values;
    std::vector<StringId> export_specifier;

    std::vector<StringId> enumerator_name;
    std::vector<Syntax> enumerator_initializer;
};

} // namespace lispb::cpp::ir
