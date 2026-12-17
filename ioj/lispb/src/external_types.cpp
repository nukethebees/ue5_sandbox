#include <lispb/schema/external_types.h>

#include <cassert>

namespace lispb::schema {

auto ExternalTypes::append(LanguageKeyword format) -> TypeDefinitionId {
    auto const row{static_cast<std::uint32_t>(float_formats.size())};
    float_formats.push_back(format);

    return TypeDefinitionId{(static_cast<std::uint32_t>(TypeDefinitionKind::external) << 24) | row};
}

auto ExternalTypes::index(TypeDefinitionId const id) const -> std::uint32_t {
    assert(id.kind() == TypeDefinitionKind::external);

    auto const row{id.index()};
    assert(row < float_formats.size());

    return row;
}
} // namespace lispb::schema
