#include <lispb/schema/declarations/type_refs.h>

#include "schema_columns.h"

#include <cassert>

namespace lispb {

auto TypeRefs::append() -> TypeRefId {
    auto const index{static_cast<std::uint32_t>(name.size())};
    lispb::detail::append_defaults(name, suffix, nested);

    return TypeRefId{index + 1};
}

auto TypeRefs::logical(TypeRefId id) const -> ReferenceName const* {
    auto found{logical_names.find(id)};
    return found == logical_names.end() ? nullptr : &found->second;
}

auto TypeRefs::unprefixed(TypeRefId id) const -> StringId {
    auto const* reference{logical(id)};
    return reference ? reference->spelling : name[id];
}

}
