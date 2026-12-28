#include <lispb/enums.h>

#include <algorithm>
#include <cstdint>

namespace lispb {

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
