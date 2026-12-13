#pragma once

#include <lispb/indexed_column.h>
#include <lispb/schema/indices.h>
#include <lispb/schema/semantic_range.h>
#include <lispb/schema/type_definition_id.h>

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace lispb::schema {

struct TaggedUnionTypes {
    using Index = TaggedIndex<TypeDefinitionId, TypeDefinitionKind::tagged_union>;

    [[nodiscard]] auto append(ChildOccurrenceId tag_member,
                              std::span<ChildOccurrenceId const> values,
                              std::span<std::uint64_t const> codes) -> TypeDefinitionId;
    [[nodiscard]] auto cases_of(TypeDefinitionId id) const -> std::span<ChildOccurrenceId const>;
    [[nodiscard]] auto codes_of(TypeDefinitionId id) const -> std::span<std::uint64_t const>;

    IndexedColumn<ChildOccurrenceId, Index> tag;
    IndexedColumn<std::optional<std::uint32_t>, Index> bits;
    IndexedColumn<ResolvedOccurrenceId, Index> storage_type;
    IndexedColumn<SemanticRange, Index> cases;
    std::vector<ChildOccurrenceId> case_values;
    std::vector<std::uint64_t> case_codes;
};

}
