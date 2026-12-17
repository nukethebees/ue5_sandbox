#pragma once

#include <lispb/cpp/indices.h>
#include <lispb/cpp/nodes.h>
#include <lispb/indices.h>
#include <lispb/schema/declarations/child_occurrences.h>
#include <lispb/schema/declarations/declaration_handle.h>

#include <map>
#include <vector>

namespace lispb::cpp::detail {
struct LoweringContext;

struct EnumAccessorMember {
    StringId enumerator;
    StringId field;
    CppTypeId value_type;
    std::vector<StringId> elements{};
};

auto lower_enum_accessors(LoweringContext& context,
                          DeclarationHandle record,
                          std::map<ChildOccurrenceId, EnumAccessorMember> const& members,
                          bool packed) -> Nodes;
}
