#pragma once

#include <lispb/schema/declarations/declaration_handle.h>

namespace lispb::cpp::detail {
struct DeclarationEmission;
struct LoweringContext;

auto lower_enum_array(LoweringContext& ctx, DeclarationHandle array) -> DeclarationEmission;
}
