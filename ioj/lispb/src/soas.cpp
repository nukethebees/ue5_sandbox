#include <lispb/soas.h>

#include "schema_columns.h"

#include <cassert>
#include <cstdint>

namespace lispb {

auto Soas::append_column() -> SoaColumnId {
    assert(column_name.size() < UINT32_MAX);
    auto const index{static_cast<std::uint32_t>(column_name.size())};
    lispb::detail::append_defaults(
        column_name, column_type, column_equivalent_member, column_equivalent_accessor);

    return SoaColumnId{index + 1};
}

}
