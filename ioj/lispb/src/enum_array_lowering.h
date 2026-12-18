#pragma once

#include <lispb/schema_indices.h>

namespace lispb::cpp::detail {
struct DeclarationEmission;
struct LoweringContext;

auto lower_enum_array(LoweringContext& ctx, TypeId array) -> DeclarationEmission;
}
