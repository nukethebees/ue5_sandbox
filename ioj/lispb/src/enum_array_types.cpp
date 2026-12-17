#include <lispb/schema/enum_array_types.h>

#include <cassert>

namespace lispb::schema {

auto EnumArrayTypes::append() -> TypeDefinitionId {
    auto const row{static_cast<std::uint32_t>(index_type.size())};
    index_type.push_back({});
    value_type.push_back({});
    field_names.emplace_back();
    return TypeDefinitionId{(static_cast<std::uint32_t>(TypeDefinitionKind::enum_array) << 24) |
                            row};
}
auto EnumArrayTypes::index(TypeDefinitionId const id) const -> std::uint32_t {
    assert(id.kind() == TypeDefinitionKind::enum_array);
    auto const row{id.index()};
    assert(row < index_type.size());
    return row;
}

} // namespace lispb::schema
