#pragma once

#include <lispb/cpp/indices.h>

#include <vector>

namespace lispb::codegen::ir {

struct SizeofExprs {
    std::vector<CppTypeId> type;
};

} // namespace lispb::codegen::ir
