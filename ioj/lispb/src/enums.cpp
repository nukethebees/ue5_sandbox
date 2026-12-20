#include <lispb/enums.h>

#include "semantic_columns.h"

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <limits>

namespace lispb {

auto Enums::append_enumerator() -> std::uint32_t {
    assert(enumerator_name.size() < std::numeric_limits<std::uint32_t>::max());
    auto const index{static_cast<std::uint32_t>(enumerator_name.size())};
    lispb::detail::append_defaults(enumerator_name,
                                   enumerator_code,
                                   enumerator_display_name,
                                   enumerator_serialized_name,
                                   enumerator_groups);

    return index;
}

auto Enums::distinct_members(TypeId id, StringId group) const -> std::vector<std::uint32_t> {
    std::vector<std::uint32_t> members;
    for (auto value : values(id)) {
        if (std::ranges::contains(enumerator_groups[value], group)) {
            members.push_back(value);
        }
    }

    auto code = [&](std::uint32_t value) { return enumerator_code[value]; };
    std::ranges::stable_sort(members, {}, code);
    auto const duplicates{std::ranges::unique(members, {}, code)};
    members.erase(duplicates.begin(), duplicates.end());
    return members;
}

}
