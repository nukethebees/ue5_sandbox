#pragma once

#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/schema/indices.h>
#include <lispb/schema/type_definition_id.h>

#include <cstdint>
#include <vector>

namespace lispb::schema {

struct EnumArrayTypes {
    using Index = TaggedIndex<TypeDefinitionId, TypeDefinitionKind::enum_array>;

    [[nodiscard]] auto append() -> TypeDefinitionId;
    [[nodiscard]] auto index(TypeDefinitionId id) const -> std::uint32_t;

    IndexedColumn<ResolvedOccurrenceId, Index> index_type;
    IndexedColumn<ResolvedOccurrenceId, Index> value_type;
    IndexedColumn<std::vector<StringId>, Index> field_names;
};

} // namespace lispb::schema
