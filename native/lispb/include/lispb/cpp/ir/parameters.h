#pragma once

#include <lispb/cpp/indices.h>
#include <lispb/cpp/syntax.h>
#include <lispb/indices.h>

#include <vector>

namespace lispb::codegen::ir {

struct Parameters {
    std::vector<CppTypeId> type;
    std::vector<StringId> name;
    std::vector<Syntax> default_value;
};

} // namespace lispb::codegen::ir
