#pragma once
#include "lowering_context.h"

#include <lispb/cpp/cpp_ir.h>
#include <lispb/cpp/nodes.h>
#include <lispb/initializer.h>
#include <lispb/semantic_indices.h>

namespace lispb::cpp::detail {

auto lower_initializer(CppIR& ir, InitializerValues const& values, Initializer initializer)
    -> Syntax;
auto lower_posts(LoweringContext& ctx, TypeId type) -> Nodes;

}
