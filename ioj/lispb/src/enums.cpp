#include <lispb/enums.h>

#include "schema_columns.h"

#include <cassert>
#include <cstdint>

namespace lispb {

auto Enums::append_enumerator() -> EnumeratorId {
    assert(enumerator_name.size() < UINT32_MAX);
    auto const index{static_cast<std::uint32_t>(enumerator_name.size())};
    lispb::detail::append_defaults(enumerator_name,
                                   enumerator_code,
                                   enumerator_display_name,
                                   enumerator_serialized_name,
                                   enumerator_groups);

    return EnumeratorId{index + 1};
}

}
