#include <lispb/schema/declarations/soa_member_schemas.h>

#include "schema_columns.h"

#include <cassert>

namespace lispb {

auto SoaMemberSchemas::append() -> SoaMemberId {
    auto const index{static_cast<std::uint32_t>(name.size())};
    lispb::detail::append_defaults(name,
                                   type,
                                   equivalent_member,
                                   equivalent_accessor,
                                   mask_field,
                                   mask_dimensions,
                                   relationship);

    return SoaMemberId{index + 1};
}

}
