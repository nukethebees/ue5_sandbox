#pragma once

#include <lispb/cpp/cpp_file_definition.h>

#include <optional>

namespace lispb {
struct S7Exports;
}
namespace lispb::cpp {
class NodeListBuilder;
namespace detail {
struct LoweringContext;

auto lower_s7(LoweringContext& ctx, S7Exports const& exports, NodeListBuilder& header)
    -> std::optional<CppFileDefinition>;
}
}
