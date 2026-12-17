#include <lispb/schema/declarations/facade_method_schemas.h>

#include "schema_columns.h"

#include <cassert>

namespace lispb {

auto FacadeMethodSchemas::append() -> FacadeMethodId {
    auto const index{static_cast<std::uint32_t>(name.size())};
    lispb::detail::append_defaults(
        name, return_type, parameters, is_const, is_noexcept, target_name, access);
    return FacadeMethodId{index + 1};
}

}
