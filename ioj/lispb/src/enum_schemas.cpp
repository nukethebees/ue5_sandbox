#include <lispb/schema/declarations/enum_schemas.h>

#include "schema_columns.h"

#include <lispb/language_keyword.h>

#include <cassert>

namespace lispb {

auto EnumSchemas::append() -> DeclarationHandle {
    auto const index{static_cast<std::uint32_t>(name.size())};
    assert(index < 0x00fffffe);
    signedness.push_back(schema::EnumSignedness::unspecified);
    lispb::detail::append_defaults(cpp_projection,
                                   name,
                                   description,
                                   values,
                                   contiguous_groups,
                                   count,
                                   bit_width,
                                   enum_array,
                                   helpers);
    return DeclarationHandle{(static_cast<std::uint32_t>(LanguageKeyword::enum_) << 24) |
                             (index + 1)};
}

}
