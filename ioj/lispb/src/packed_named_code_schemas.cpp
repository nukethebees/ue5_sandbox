#include <lispb/schema/declarations/packed_named_code_schemas.h>

#include "schema_columns.h"

#include <cassert>

namespace lispb {

auto PackedNamedCodeSchemas::append() -> PackedNamedCodeId {
    auto const index{static_cast<std::uint32_t>(name.size())};
    lispb::detail::append_defaults(name, value, sentinel);

    return PackedNamedCodeId{index + 1};
}

}
