#include <lispb/schema/record_types.h>

namespace lispb {

auto RecordTypes::members_of(TypeId const id) const -> std::span<ResolvedChildId const> {
    auto const range{members[id]};
    return std::span{members_values}.subspan(range.begin, range.count);
}

void RecordTypes::set_members(TypeId const id, std::span<ResolvedChildId const> const values) {
    members[id] = {static_cast<std::uint32_t>(members_values.size()),
                   static_cast<std::uint32_t>(values.size())};
    members_values.insert(members_values.end(), values.begin(), values.end());
}

} // namespace lispb
