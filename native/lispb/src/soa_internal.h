#pragma once

#include "lowered_soa.h"
#include "lowering_context.h"

#include <lispb/schema/declarations/declaration_handle.h>

namespace lispb::codegen::detail {
auto lower_single_allocation(LoweringContext& ctx, DeclarationHandle schema) -> LoweredSoa;
}
