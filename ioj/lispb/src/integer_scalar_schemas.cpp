#include <lispb/schema/declarations/integer_scalar_schemas.h>

#include "schema_columns.h"

#include <lispb/language_keyword.h>

#include <cassert>

namespace lispb {

auto IntegerScalarSchemas::append() -> DeclarationHandle {
    auto const index{static_cast<std::uint32_t>(name.size())};
    assert(index < 0x00fffffe);
    lispb::detail::append_defaults(cpp_projection,
                                   name,
                                   signedness,
                                   minimum_value,
                                   maximum_value,
                                   bit_width,
                                   named_codes,
                                   operators,
                                   relationship);
    return DeclarationHandle{(static_cast<std::uint32_t>(LanguageKeyword::integer_scalar) << 24) |
                             (index + 1)};
}

}
