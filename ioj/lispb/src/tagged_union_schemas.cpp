#include <lispb/schema/declarations/tagged_union_schemas.h>

#include "schema_columns.h"

#include <lispb/language_keyword.h>

#include <cassert>

namespace lispb {

auto TaggedUnionSchemas::append() -> DeclarationHandle {
    auto const row{static_cast<std::uint32_t>(name.size())};
    assert(row < DeclarationHandle::index_mask);
    lispb::detail::append_defaults(
        name, tag_enum, tag_type, cases, case_values, bits, cpp_projection, export_specifier);
    return DeclarationHandle{(static_cast<std::uint32_t>(LanguageKeyword::tagged_union)
                              << DeclarationHandle::kind_shift) |
                             (row + 1)};
}

}
