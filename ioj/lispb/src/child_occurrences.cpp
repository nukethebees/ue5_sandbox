#include <lispb/schema/declarations/child_occurrences.h>

#include "schema_columns.h"

#include <cassert>

namespace lispb {

auto ChildOccurrences::append() -> ChildOccurrenceId {
    auto const index{static_cast<std::uint32_t>(name.size())};
    member_visibility.push_back(MemberVisibility::named);
    lispb::detail::append_defaults(
        name, type, count, enum_accessor, relationship, initializer, s7, packed_default);

    return ChildOccurrenceId{index + 1};
}

}
