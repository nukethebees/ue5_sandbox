#include <lispb/schema/declarations/function_schemas.h>

#include "schema_columns.h"

#include <cassert>

namespace lispb {

auto FunctionSchemas::append() -> FunctionSchemaId {
    auto const index{static_cast<std::uint32_t>(name.size())};
    lispb::detail::append_defaults(name,
                                   target_name,
                                   access,
                                   return_type,
                                   parameters,
                                   body_lines,
                                   append_columns,
                                   columns,
                                   dependencies,
                                   trailing_return_type,
                                   is_const,
                                   is_noexcept,
                                   is_static,
                                   is_inline,
                                   definition_in_source,
                                   template_parameters,
                                   requires_clause,
                                   is_constexpr,
                                   is_nodiscard);

    return FunctionSchemaId{index + 1};
}

}
