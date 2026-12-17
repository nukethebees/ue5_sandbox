#pragma once

#include "lowering_context.h"

#include <lispb/cpp/nodes.h>
#include <lispb/error_or.h>
#include <lispb/schema/indices.h>

#include <optional>
#include <string>

namespace lispb::cpp::detail {

struct PackedGroupField {
    std::string accessor;
    schema::TypeId logical_type;
};

auto packed_group_field(LoweringContext& ctx, schema::TypeId owner, ChildOccurrenceId member)
    -> ErrorOr<PackedGroupField>;
auto lower_record_groups(LoweringContext& ctx,
                         DeclarationHandle record,
                         CppTypeId self,
                         std::optional<schema::TypeId> packed_owner = {}) -> ErrorOr<Nodes>;

}
