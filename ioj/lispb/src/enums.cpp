#include <lispb/enums.h>

#include "schema_columns.h"

#include <algorithm>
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

auto Enums::distinct_members(TypeId id, StringId group) const -> std::vector<EnumeratorId> {
    std::vector<EnumeratorId> members;
    for (auto value : values(id)) {
        if (std::ranges::contains(enumerator_groups[value.value - 1], group)) {
            members.push_back(value);
        }
    }

    auto code = [&](EnumeratorId value) { return enumerator_code[value]; };
    std::ranges::stable_sort(members, {}, code);
    auto const duplicates{std::ranges::unique(members, {}, code)};
    members.erase(duplicates.begin(), duplicates.end());
    return members;
}

}
