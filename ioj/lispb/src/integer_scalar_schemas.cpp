#include <lispb/schema/declarations/integer_scalar_schemas.h>

#include "schema_columns.h"

#include <lispb/language_keyword.h>

#include <cassert>

namespace lispb {

auto IntegerScalarSchemas::append() -> TypeId {
    auto const index{static_cast<std::uint32_t>(name.size())};
    assert(index < 0x00fffffe);

    lispb::detail::append_defaults(name, domain, operators, relationship);
    return TypeId{LanguageKeyword::integer_scalar, index};
}

}
