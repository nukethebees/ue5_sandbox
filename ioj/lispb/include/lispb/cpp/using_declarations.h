#pragma once
#include <lispb/cpp/indices.h>
#include <lispb/indices.h>

#include <vector>

namespace lispb::cpp::ir {

struct UsingDeclarations {
    std::vector<StringId> name;
    std::vector<CppTypeId> type;
};

} // namespace lispb::cpp::ir
