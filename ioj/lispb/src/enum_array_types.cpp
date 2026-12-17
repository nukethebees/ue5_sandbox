#include <lispb/schema/enum_array_types.h>

#include "schema_columns.h"

#include <cassert>

namespace lispb::schema {

auto EnumArrayTypes::append() -> TypeDefinitionId {
    auto const row{static_cast<std::uint32_t>(index_type.size())};
    lispb::detail::append_defaults(index_type, value_type, field_names);

    return TypeDefinitionId{(static_cast<std::uint32_t>(TypeDefinitionKind::enum_array) << 24) |
                            row};
}

} // namespace lispb::schema
