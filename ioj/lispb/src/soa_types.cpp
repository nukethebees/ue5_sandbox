#include <lispb/schema/soa_types.h>

namespace lispb {

auto SoaTypes::columns_of(TypeId const id) const -> std::span<SoaColumnId const> {
    auto const range{columns[id]};
    return std::span{columns_values}.subspan(range.begin, range.count);
}

void SoaTypes::set_columns(TypeId const id, std::span<SoaColumnId const> const values) {
    columns[id] = {static_cast<std::uint32_t>(columns_values.size()),
                   static_cast<std::uint32_t>(values.size())};
    columns_values.insert(columns_values.end(), values.begin(), values.end());
}
} // namespace lispb
