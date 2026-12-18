#include <lispb/packed_named_codes.h>

#include "schema_columns.h"

#include <cstdint>

namespace lispb {

auto PackedNamedCodes::append() -> PackedNamedCodeId {
    auto const index{static_cast<std::uint32_t>(name.size())};
    lispb::detail::append_defaults(name, value);

    return PackedNamedCodeId{index + 1};
}

}
