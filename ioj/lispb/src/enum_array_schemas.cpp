#include <lispb/schema/declarations/enum_array_schemas.h>

#include "schema_columns.h"

#include <cassert>

namespace lispb {

auto EnumArraySchemas::append() -> TypeId {
    auto const row{static_cast<std::uint32_t>(name.size())};
    assert(row < TypeId::index_mask);

    lispb::detail::append_defaults(name, s7_projection, field_names, index_type, value_type);
    return TypeId{LanguageKeyword::enum_array, row};
}

}
