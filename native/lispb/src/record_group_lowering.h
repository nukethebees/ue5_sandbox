#pragma once

#include "lowering_context.h"

#include <codegen/ast/nodes.h>
#include <lispb/schema/indices.h>

#include <optional>
#include <string>

namespace lispb::codegen::detail {

struct PackedGroupField {
    std::string accessor;
    schema::TypeId logical_type;
};

auto packed_group_field(LoweringContext& ctx, schema::TypeId owner, ChildOccurrenceId member)
    -> PackedGroupField;
auto lower_record_groups(LoweringContext& ctx,
                         DeclarationHandle record,
                         CppTypeId self,
                         std::optional<schema::TypeId> packed_owner = {}) -> Nodes;

}
