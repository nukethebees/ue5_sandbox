#include "schema_columns.h"

#include <lispb/schema/child_occurrences.h>

#include <cassert>

namespace lispb::schema {

auto ChildOccurrences::append() -> ChildOccurrenceId {
    auto const id{ChildOccurrenceId{static_cast<std::uint32_t>(name.size() + 1)}};
    lispb::detail::append_defaults(source, name, semantic_type, count, relationship, default_value);

    return id;
}

}
