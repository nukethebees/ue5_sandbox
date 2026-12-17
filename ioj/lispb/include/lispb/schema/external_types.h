#pragma once

#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/type_definition_id.h>

#include <cstdint>
#include <optional>
#include <vector>

namespace lispb::schema {

struct ExternalTypes {
    [[nodiscard]] auto append() -> TypeDefinitionId;
    [[nodiscard]] auto index(TypeDefinitionId id) const -> std::uint32_t;

    std::vector<std::optional<IntegerDomainId>> integer_semantics;
};

} // namespace lispb::schema
