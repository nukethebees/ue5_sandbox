#pragma once

#include <lispb/error_or.h>
#include <lispb/schema/declarations/declaration_handle.h>

namespace lispb::cpp::detail {
struct DeclarationEmission;
struct LoweringContext;

auto lower_enum_array(LoweringContext& ctx, DeclarationHandle array)
    -> ErrorOr<DeclarationEmission>;
}
