#include <lispb/schema/external_types.h>

#include <cassert>

namespace lispb::schema {

auto ExternalTypes::append() -> TypeDefinitionId {
    auto const row{static_cast<std::uint32_t>(integer_semantics.size())};
    integer_semantics.push_back({});
    return TypeDefinitionId{(static_cast<std::uint32_t>(TypeDefinitionKind::external) << 24) | row};
}
auto ExternalTypes::index(TypeDefinitionId const id) const -> std::uint32_t {
    assert(id.kind() == TypeDefinitionKind::external);
    auto const row{id.index()};
    assert(row < integer_semantics.size());
    return row;
}
} // namespace lispb::schema
