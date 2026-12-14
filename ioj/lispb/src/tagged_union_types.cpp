#include <lispb/schema/tagged_union_types.h>

#include <cassert>

namespace lispb::schema {

auto TaggedUnionTypes::append(ChildOccurrenceId const tag_member,
                              std::span<ChildOccurrenceId const> const values,
                              std::span<std::uint64_t const> const codes) -> TypeDefinitionId {
    assert(values.size() == codes.size());
    auto const row{static_cast<std::uint32_t>(cases.size())};
    tag.push_back(tag_member);
    bits.emplace_back();
    storage_type.emplace_back();
    cases.push_back({static_cast<std::uint32_t>(case_values.size()),
                     static_cast<std::uint32_t>(values.size())});
    case_values.insert(case_values.end(), values.begin(), values.end());
    case_codes.insert(case_codes.end(), codes.begin(), codes.end());
    return TypeDefinitionId{(static_cast<std::uint32_t>(TypeDefinitionKind::tagged_union)
                             << TypeDefinitionId::kind_shift) |
                            row};
}
auto TaggedUnionTypes::cases_of(TypeDefinitionId const id) const
    -> std::span<ChildOccurrenceId const> {
    auto const range{cases[id]};
    return std::span{case_values}.subspan(range.begin, range.count);
}
auto TaggedUnionTypes::codes_of(TypeDefinitionId const id) const -> std::span<std::uint64_t const> {
    auto const range{cases[id]};
    return std::span{case_codes}.subspan(range.begin, range.count);
}

} // namespace lispb::schema
