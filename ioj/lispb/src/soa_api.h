#pragma once

#include "lowered_soa.h"
#include "lowering_context.h"
#include "soa_receiver.h"

#include <lispb/cpp/indices.h>
#include <lispb/error_or.h>
#include <lispb/indices.h>
#include <lispb/schema/declarations/soa_schemas.h>

#include <span>
#include <string>
#include <string_view>

namespace lispb::cpp::detail {

auto schema_rows(LoweringContext& ctx, DeclarationHandle schema) -> Nodes;
auto soa_row_operations(LoweringContext& ctx,
                        DeclarationHandle schema,
                        SoaReceiver receiver,
                        std::string const& type_name,
                        CppTypeId base) -> CppTypeId;
auto lower_soa_api(LoweringContext& ctx,
                   DeclarationHandle schema,
                   SoaReceiver receiver,
                   std::string const& type_name) -> ErrorOr<LoweredSoa>;
}
