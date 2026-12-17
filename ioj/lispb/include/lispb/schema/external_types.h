#pragma once

#include <lispb/language_keyword.h>
#include <lispb/schema/type_definition_id.h>

#include <cstdint>
#include <vector>

namespace lispb::schema {

struct ExternalTypes {
    [[nodiscard]] auto append(LanguageKeyword format = {}) -> TypeDefinitionId;
    [[nodiscard]] auto index(TypeDefinitionId id) const -> std::uint32_t;

    std::vector<LanguageKeyword> float_formats;
};

} // namespace lispb::schema
