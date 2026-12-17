#include <lispb/schema/integer_scalar_types.h>

#include "schema_columns.h"

#include <cassert>

namespace lispb::schema {

auto IntegerScalarTypes::append() -> TypeDefinitionId {
    auto const row{static_cast<std::uint32_t>(signedness.size())};
    lispb::detail::append_defaults(
        signedness, minimum_value, maximum_value, bit_width, named_codes, relationship);
    return TypeDefinitionId{(static_cast<std::uint32_t>(TypeDefinitionKind::integer_scalar) << 24) |
                            row};
}

} // namespace lispb::schema
