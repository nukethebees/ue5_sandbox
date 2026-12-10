#pragma once

#include <lispb/cpp/indices.h>
#include <lispb/cpp/return_syntax.h>
#include <lispb/indices.h>

#include <cstdint>
#include <optional>
#include <vector>

namespace lispb::cpp::ir {

struct FunctionNodes {
    std::vector<FunctionId> function;
    std::vector<std::optional<CppTypeId>> owner;
    std::vector<std::uint8_t> declaration;
    std::vector<std::uint8_t> is_header;
    std::vector<std::optional<ReturnSyntax>> return_syntax;
};

} // namespace lispb::cpp::ir
