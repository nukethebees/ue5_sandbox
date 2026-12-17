#pragma once

#include <lispb/cpp/indices.h>
#include <lispb/cpp/nodes.h>
#include <lispb/schema/indices.h>

#include <span>

namespace lispb::cpp::detail {
struct LoweringContext;

auto lower_enum_accessors(LoweringContext& context, TypeId record, std::span<CppTypeId const> types)
    -> Nodes;
}
