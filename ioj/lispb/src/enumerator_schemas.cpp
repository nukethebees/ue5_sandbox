#include <lispb/schema/declarations/enumerator_schemas.h>

#include "schema_columns.h"

#include <cassert>

namespace lispb {

auto EnumeratorSchemas::append() -> EnumeratorId {
    auto const index{static_cast<std::uint32_t>(name.size())};
    lispb::detail::append_defaults(
        name, initializer, display_name, serialized_name, sentinel, groups);

    return EnumeratorId{index + 1};
}

}
