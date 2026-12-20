#include <lispb/soas.h>

#include "semantic_columns.h"

#include <cassert>
#include <cstdint>
#include <limits>

namespace lispb {

auto Soas::append_column() -> std::uint32_t {
    assert(column_name.size() < std::numeric_limits<std::uint32_t>::max());
    auto const index{static_cast<std::uint32_t>(column_name.size())};
    lispb::detail::append_defaults(
        column_name, column_type, column_equivalent_member, column_equivalent_accessor);

    return index;
}

}
