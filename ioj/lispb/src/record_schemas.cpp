#include <lispb/schema/declarations/record_schemas.h>

#include "schema_columns.h"

#include <lispb/language_keyword.h>

#include <cassert>

namespace lispb {

auto RecordSchemas::append() -> DeclarationHandle {
    auto const index{static_cast<std::uint32_t>(name.size())};
    assert(index < 0x00fffffe);
    comparison.push_back(lispb::LanguageKeyword::none);
    lispb::detail::append_defaults(cpp_projection,
                                   packed,
                                   bits,
                                   invalid_value,
                                   bit_order,
                                   name,
                                   constraint_policy,
                                   generate_member_names,
                                   constructor,
                                   s7_projection,
                                   members,
                                   groups,
                                   export_specifier,
                                   functions);
    return DeclarationHandle{(static_cast<std::uint32_t>(LanguageKeyword::record) << 24) |
                             (index + 1)};
}

}
