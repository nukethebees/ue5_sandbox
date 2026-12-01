#pragma once

#include <lispb/schema/type_definition_id.h>

#include <cstdint>
#include <optional>
#include <vector>

namespace lispb::schema {

struct ExternalTypes {
    [[nodiscard]] auto append() -> TypeDefinitionId;
    [[nodiscard]] auto index(TypeDefinitionId id) const -> std::uint32_t;

    std::vector<std::optional<TypeDefinitionId>> integer_semantics;
};

} // namespace lispb::schema
