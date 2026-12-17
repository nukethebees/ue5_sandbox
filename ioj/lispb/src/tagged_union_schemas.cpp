#include <lispb/schema/declarations/tagged_union_schemas.h>

#include "schema_columns.h"

#include <lispb/language_keyword.h>

#include <cassert>

namespace lispb {

auto TaggedUnionSchemas::index(DeclarationHandle id) const -> std::uint32_t {
    auto const row{Indexing::offset(id)};
    assert(row < name.size());
    return row;
}
auto TaggedUnionSchemas::append() -> DeclarationHandle {
    auto const row{static_cast<std::uint32_t>(name.size())};
    assert(row < DeclarationHandle::index_mask);
    name.emplace_back();
    tag_enum.emplace_back();
    tag_type.emplace_back();
    inferred_tag_name.push_back(false);
    cases.emplace_back();
    case_values.emplace_back();
    bits.emplace_back();
    cpp_projection.push_back(false);
    export_specifier.emplace_back();
    return DeclarationHandle{(static_cast<std::uint32_t>(LanguageKeyword::tagged_union)
                              << DeclarationHandle::kind_shift) |
                             (row + 1)};
}
void TaggedUnionSchemas::clear() {
    detail::clear_schema_columns(name,
                                 tag_enum,
                                 tag_type,
                                 inferred_tag_name,
                                 cases,
                                 case_values,
                                 bits,
                                 cpp_projection,
                                 export_specifier);
}

}
