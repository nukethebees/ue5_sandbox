#include <lispb/schema/resolved_children.h>

#include "schema_columns.h"

#include <cassert>

namespace lispb {

auto ResolvedChildren::append() -> ResolvedChildId {
    auto const id{ResolvedChildId{static_cast<std::uint32_t>(name.size() + 1)}};
    lispb::detail::append_defaults(source, name, semantic_type, count, relationship, default_value);

    return id;
}

}
