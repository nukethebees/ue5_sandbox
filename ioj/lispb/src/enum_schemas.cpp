#include <lispb/schema/declarations/enum_schemas.h>

#include "schema_columns.h"

#include <lispb/language_keyword.h>

#include <cassert>

namespace lispb {

auto EnumSchemas::index(DeclarationHandle id) const -> std::uint32_t {
    auto const row{Indexing::offset(id)};
    assert(row < name.size());
    return row;
}
auto EnumSchemas::append() -> DeclarationHandle {
    auto const index{static_cast<std::uint32_t>(name.size())};
    assert(index < 0x00fffffe);
    cpp_projection.push_back({});
    name.push_back({});
    description.push_back({});
    s7_tag.push_back({});
    underlying_type.push_back({});
    values.push_back({});
    declared_values.push_back({});
    ordering.push_back(lispb::LanguageKeyword::manual);
    group_order.push_back({});
    contiguous_groups.push_back({});
    count.push_back({});
    bit_width.push_back({});
    signedness.push_back(schema::EnumSignedness::unspecified);
    enum_array.push_back(false);
    native_api.push_back(false);
    helpers.push_back({});
    return DeclarationHandle{(static_cast<std::uint32_t>(LanguageKeyword::enum_) << 24) |
                             (index + 1)};
}
void EnumSchemas::clear() {
    detail::clear_schema_columns(cpp_projection,
                                 name,
                                 description,
                                 s7_tag,
                                 underlying_type,
                                 values,
                                 declared_values,
                                 ordering,
                                 group_order,
                                 contiguous_groups,
                                 count,
                                 bit_width,
                                 signedness,
                                 enum_array,
                                 native_api,
                                 helpers);
}

}
