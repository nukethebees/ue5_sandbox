#pragma once
#include "lowering_context.h"

#include <lispb/cpp/cpp_ir.h>
#include <lispb/cpp/indices.h>
#include <lispb/cpp/nodes.h>
#include <lispb/schema_indices.h>
#include <lispb/schema_initializer.h>

namespace lispb::cpp::detail {

auto lower_initializer(LoweringContext& ctx, SchemaInitializer initializer, CppTypeId destination)
    -> Syntax;
auto lower_posts(LoweringContext& ctx, TypeId type) -> Nodes;

}
