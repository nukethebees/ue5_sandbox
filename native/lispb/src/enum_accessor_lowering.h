#pragma once

#include <lispb/cpp/indices.h>
#include <lispb/cpp/nodes.h>
#include <lispb/indices.h>
#include <lispb/schema/declarations/child_occurrences.h>

#include <span>
#include <vector>

namespace lispb::codegen::detail {
struct LoweringContext;

struct EnumAccessorMember {
    EnumAccessorKey key;
    StringId field;
    CppTypeId value_type;
    std::vector<StringId> elements{};
};

auto lower_enum_accessors(LoweringContext& context,
                          std::span<EnumAccessorMember const> members,
                          bool packed) -> Nodes;
}
