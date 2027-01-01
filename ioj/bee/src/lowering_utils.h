#pragma once
#include "lowering_context.h"

#include <bee/cpp/nodes.h>
#include <bee/type_id.h>

namespace bee::cpp::detail {

auto lower_posts(LoweringContext& ctx, TypeId type) -> Nodes;

}
