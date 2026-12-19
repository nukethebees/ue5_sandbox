#pragma once

#include <lispb/schema_indices.h>

namespace lispb::cpp::detail {
struct DeclarationEmission;
struct LoweringContext;

void lower_record_reader(LoweringContext& ctx, TypeId record, DeclarationEmission& emission);
}
