#include <lispb/schema/record_types.h>

#include "schema_columns.h"

#include <cassert>

namespace lispb::schema {

auto RecordTypes::append() -> TypeDefinitionId {
    auto const row{static_cast<std::uint32_t>(members.size())};
    bit_order.push_back(lispb::LanguageKeyword::lsb_first);
    lispb::detail::append_defaults(
        members, readers, fields, arguments, packed, bits, invalid_raw_value);

    return TypeDefinitionId{(static_cast<std::uint32_t>(TypeDefinitionKind::record) << 24) | row};
}

auto RecordTypes::members_of(TypeDefinitionId const id) const
    -> std::span<ChildOccurrenceId const> {
    auto const range{members[id]};
    return std::span{members_values}.subspan(range.begin, range.count);
}

void RecordTypes::set_members(TypeDefinitionId const id,
                              std::span<ChildOccurrenceId const> const values) {
    members[id] = {static_cast<std::uint32_t>(members_values.size()),
                   static_cast<std::uint32_t>(values.size())};
    members_values.insert(members_values.end(), values.begin(), values.end());
}

} // namespace lispb::schema
