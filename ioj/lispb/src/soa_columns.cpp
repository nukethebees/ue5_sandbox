#include <lispb/soa_columns.h>

#include "schema_columns.h"

#include <cassert>

namespace lispb {

auto SoaColumns::append() -> SoaColumnId {
    auto const index{static_cast<std::uint32_t>(name.size())};
    lispb::detail::append_defaults(name,
                                   type,
                                   equivalent_member,
                                   equivalent_accessor,
                                   mask_field,
                                   mask_dimensions,
                                   relationship);

    return SoaColumnId{index + 1};
}

}
