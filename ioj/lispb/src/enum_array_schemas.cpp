#include <lispb/schema/declarations/enum_array_schemas.h>

#include "schema_columns.h"

#include <cassert>

namespace lispb {

auto EnumArraySchemas::index(DeclarationHandle id) const -> std::uint32_t {
    auto const row{Indexing::offset(id)};
    assert(row < name.size());
    return row;
}

auto EnumArraySchemas::append() -> DeclarationHandle {
    auto const row{static_cast<std::uint32_t>(name.size())};
    assert(row < DeclarationHandle::index_mask);
    name.push_back({});
    cpp_projection.push_back(false);
    s7_projection.push_back({});
    index_type.push_back({});
    value_type.push_back({});
    return DeclarationHandle{
        (static_cast<std::uint32_t>(LanguageKeyword::enum_array) << DeclarationHandle::kind_shift) |
        (row + 1)};
}

void EnumArraySchemas::clear() {
    detail::clear_schema_columns(name, cpp_projection, s7_projection, index_type, value_type);
}

}
