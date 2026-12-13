#include <lispb/schema/declarations/type_refs.h>

#include <cassert>

namespace lispb {

auto TypeRefs::index(TypeRefId id) const -> std::uint32_t {
    auto const row{Indexing::offset(id)};
    assert(row < name.size());
    return row;
}
auto TypeRefs::append() -> TypeRefId {
    auto const index{static_cast<std::uint32_t>(name.size())};
    name.push_back({});
    suffix.push_back({});
    nested.push_back({});
    return TypeRefId{index + 1};
}
auto TypeRefs::logical(TypeRefId id) const -> ReferenceName const* {
    auto found{logical_names.find(id)};
    return found == logical_names.end() ? nullptr : &found->second;
}
auto TypeRefs::unprefixed(TypeRefId id) const -> StringId {
    auto const* reference{logical(id)};
    return reference ? reference->spelling : name[id];
}
void TypeRefs::clear() {
    logical_names.clear();
    name.clear();
    suffix.clear();
    nested.clear();
}

}
