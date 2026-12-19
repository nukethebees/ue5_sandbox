#pragma once

#include "lowering_context.h"
#include "soa_receiver.h"

#include <lispb/cpp/indices.h>
#include <lispb/cpp/nodes.h>
#include <lispb/indices.h>

#include <string>

namespace lispb::cpp::detail {

auto schema_rows(LoweringContext& ctx, TypeId schema) -> Nodes;
auto soa_row_operations(LoweringContext& ctx,
                        SoaReceiver receiver,
                        std::string const& type_name,
                        CppTypeId base) -> CppTypeId;
}
