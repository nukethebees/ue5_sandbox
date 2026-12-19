#include <lispb/soas.h>

#include "schema_columns.h"

#include <cstdint>

namespace lispb {

auto Soas::append_column() -> SoaColumnId {
    auto const index{static_cast<std::uint32_t>(column_name.size())};
    lispb::detail::append_defaults(column_name,
                                   column_type,
                                   column_equivalent_member,
                                   column_equivalent_accessor,
                                   column_mask_field,
                                   column_mask_dimensions);

    return SoaColumnId{index + 1};
}

}
