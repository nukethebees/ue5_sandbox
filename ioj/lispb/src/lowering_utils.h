#pragma once
#include "lowering_context.h"

#include <lispb/cpp/nodes.h>
#include <lispb/type_id.h>

namespace lispb::cpp::detail {

auto lower_posts(LoweringContext& ctx, TypeId type) -> Nodes;

}
