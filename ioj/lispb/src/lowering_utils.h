#pragma once
#include "lowering_context.h"

#include <lispb/cpp/cpp_ir.h>
#include <lispb/cpp/indices.h>
#include <lispb/cpp/node_id.h>
#include <lispb/cpp/nodes.h>
#include <lispb/declaration_schema.h>
#include <lispb/error_or.h>
#include <lispb/indices.h>
#include <lispb/schema_initializer.h>
#include <lispb/schema_range.h>
#include <lispb/syntax_indices.h>

#include <span>
#include <string>
#include <string_view>

namespace lispb::cpp::detail {

auto lower_initializer(LoweringContext& ctx, SchemaInitializer initializer, CppTypeId destination)
    -> Syntax;
auto lower_posts(LoweringContext& ctx, TypeId type) -> Nodes;

}
