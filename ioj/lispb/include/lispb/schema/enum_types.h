#pragma once

#include <lispb/indexed_column.h>
#include <lispb/schema/indices.h>
#include <lispb/schema/type_definition_id.h>

#include <cstdint>
#include <optional>

namespace lispb::schema {

struct EnumTypes {
    using Index = TaggedIndex<TypeDefinitionId, TypeDefinitionKind::enumeration>;

    [[nodiscard]] auto append() -> TypeDefinitionId;
    [[nodiscard]] auto index(TypeDefinitionId id) const -> std::uint32_t;

    IndexedColumn<ResolvedOccurrenceId, Index> underlying_type;
    IndexedColumn<EnumDomainId, Index> domain;
    IndexedColumn<std::optional<std::uint8_t>, Index> bit_width;
};

} // namespace lispb::schema
