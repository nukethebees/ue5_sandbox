#include <lispb/schema/declarations/fixed_point_schemas.h>

#include "schema_columns.h"

#include <lispb/language_keyword.h>

#include <cassert>

namespace lispb {

auto FixedPointSchemas::index(DeclarationHandle id) const -> std::uint32_t {
    auto const row{Indexing::offset(id)};
    assert(row < name.size());
    return row;
}
auto FixedPointSchemas::append() -> DeclarationHandle {
    auto const index{static_cast<std::uint32_t>(name.size())};
    assert(index < 0x00fffffe);
    cpp_projection.push_back({});
    name.push_back({});
    form.push_back(lispb::LanguageKeyword::binary_point);
    signedness.push_back({});
    total_bits.push_back({});
    fractional_bits.push_back({});
    rounding.push_back(lispb::LanguageKeyword::nearest_even);
    minimum_value.push_back(std::nullopt);
    maximum_value.push_back(std::nullopt);
    return DeclarationHandle{(static_cast<std::uint32_t>(LanguageKeyword::fixed_point) << 24) |
                             (index + 1)};
}
void FixedPointSchemas::clear() {
    detail::clear_schema_columns(cpp_projection,
                                 name,
                                 form,
                                 signedness,
                                 total_bits,
                                 fractional_bits,
                                 rounding,
                                 minimum_value,
                                 maximum_value);
}

}
