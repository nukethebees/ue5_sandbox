#pragma once

#include <bee/cpp/cpp_file_definition.h>

#include <optional>

namespace bee {
struct S7Exports;
}
namespace bee::cpp {
class NodeListBuilder;
namespace detail {
struct LoweringContext;

auto lower_s7(LoweringContext& ctx, S7Exports const& exports, NodeListBuilder& header)
    -> std::optional<CppFileDefinition>;
}
}
