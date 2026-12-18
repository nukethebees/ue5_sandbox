#pragma once

#include "lowering_context.h"

#include <lispb/cpp/nodes.h>
#include <lispb/schema_indices.h>

#include <optional>
#include <string>

namespace lispb::cpp::detail {

auto lower_record_groups(LoweringContext& ctx, TypeId record, CppTypeId self) -> Nodes;

}
