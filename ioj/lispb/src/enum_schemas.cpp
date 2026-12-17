#include <lispb/schema/declarations/enum_schemas.h>

#include "schema_columns.h"

#include <lispb/language_keyword.h>

#include <cassert>

namespace lispb {

auto EnumSchemas::append() -> TypeId {
    auto const index{static_cast<std::uint32_t>(name.size())};
    assert(index < 0x00fffffe);

    signedness.push_back(EnumSignedness::unspecified);
    lispb::detail::append_defaults(
        name, description, values, contiguous_groups, count, bit_width, enum_array, helpers);

    return TypeId{LanguageKeyword::enum_, index};
}

}
