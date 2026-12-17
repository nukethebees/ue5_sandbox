#pragma once

#include <lispb/error_or.h>
#include <lispb/indices.h>
#include <lispb/schema/declarations/declaration_handle.h>
#include <lispb/schema/indices.h>

#include <vector>

namespace lispb::schema {
class TypeGraph;
}

namespace lispb::cpp::detail {
struct DeclarationEmission;
struct LoweringContext;

auto enum_array_field_names(Diagnostics& diagnostics,
                            schema::TypeGraph const& graph,
                            schema::TypeId type) -> ErrorOr<std::vector<StringId>>;
auto lower_enum_array(LoweringContext& ctx, DeclarationHandle array)
    -> ErrorOr<DeclarationEmission>;
}
