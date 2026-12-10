#pragma once

#include <lispb/schema/declarations/declaration_handle.h>
#include <lispb/schema/type_definition_id.h>

#include <cstdint>
#include <vector>

namespace lispb::schema {

struct FacadeTypes {
    [[nodiscard]] auto append() -> TypeDefinitionId;
    [[nodiscard]] auto index(TypeDefinitionId id) const -> std::uint32_t;
    std::vector<lispb::DeclarationHandle> source;
};

} // namespace lispb::schema
