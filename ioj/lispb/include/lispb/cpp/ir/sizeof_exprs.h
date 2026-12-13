#pragma once

#include <lispb/cpp/indices.h>

#include <vector>

namespace lispb::cpp::ir {

struct SizeofExprs {
    std::vector<CppTypeId> type;
};

} // namespace lispb::cpp::ir
