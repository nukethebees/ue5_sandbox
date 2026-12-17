#pragma once

#include "lowering_context.h"

#include <lispb/cpp/nodes.h>
#include <lispb/error_or.h>
#include <lispb/schema/indices.h>

#include <optional>
#include <string>

namespace lispb::cpp::detail {

auto lower_record_groups(LoweringContext& ctx, DeclarationHandle record, CppTypeId self)
    -> ErrorOr<Nodes>;

}
