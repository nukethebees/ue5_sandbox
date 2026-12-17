#include <lispb/schema/integer_scalar_types.h>

#include <cassert>

namespace lispb::schema {

auto IntegerScalarTypes::append() -> TypeDefinitionId {
    auto const row{static_cast<std::uint32_t>(domain.size())};
    domain.emplace_back();
    relationship.emplace_back();

    return TypeDefinitionId{(static_cast<std::uint32_t>(TypeDefinitionKind::integer_scalar) << 24) |
                            row};
}

} // namespace lispb::schema
