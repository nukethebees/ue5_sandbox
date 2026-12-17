#include <lispb/schema/declarations/soa_schemas.h>

#include "schema_columns.h"

#include <lispb/language_keyword.h>

#include <cassert>

namespace lispb {

auto SoaSchemas::append() -> DeclarationHandle {
    auto const index{static_cast<std::uint32_t>(name.size())};
    assert(index < 0x00fffffe);

    lispb::detail::append_defaults(name,
                                   members,
                                   export_specifier,
                                   functions,
                                   mutable_view_functions,
                                   using_declarations,
                                   equivalent_type,
                                   equivalent_constructor,
                                   field_mask_name,
                                   field_enum_name,
                                   const_view_functions);
    return DeclarationHandle{(static_cast<std::uint32_t>(LanguageKeyword::table) << 24) |
                             (index + 1)};
}

}
