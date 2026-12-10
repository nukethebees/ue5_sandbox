#include <lispb/schema/declarations/child_occurrences.h>

#include <cassert>

namespace lispb::codegen {

auto ChildOccurrences::index(ChildOccurrenceId id) const -> std::uint32_t {
    auto const row{Indexing::offset(id)};
    assert(row < name.size());
    return row;
}
auto ChildOccurrences::append() -> ChildOccurrenceId {
    auto const index{static_cast<std::uint32_t>(name.size())};
    kind.push_back(ChildOccurrenceKind::value);
    member_visibility.push_back(MemberVisibility::named);
    name.push_back({});
    type.push_back({});
    count.push_back({});
    bits.push_back({});
    case_label.push_back({});
    enum_accessor.emplace_back();
    tag.push_back({});
    relationship.push_back({});
    initializer.push_back({});
    s7.push_back({});
    default_value.push_back({});
    return ChildOccurrenceId{index + 1};
}
void ChildOccurrences::clear() {
    kind.clear();
    member_visibility.clear();
    name.clear();
    type.clear();
    count.clear();
    bits.clear();
    case_label.clear();
    enum_accessor.clear();
    tag.clear();
    relationship.clear();
    initializer.clear();
    s7.clear();
    default_value.clear();
}

}
