#include <lispb/schema/declarations/parameter_schemas.h>

#include "schema_columns.h"

#include <cassert>

namespace lispb {

auto ParameterSchemas::append() -> ParameterId {
    auto const index{static_cast<std::uint32_t>(name.size())};
    lispb::detail::append_defaults(type, name, default_value, is_pack);

    return ParameterId{index + 1};
}

}
