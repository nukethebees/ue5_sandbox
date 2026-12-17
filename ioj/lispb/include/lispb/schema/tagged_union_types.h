#pragma once

#include <lispb/indexed_column.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/indices.h>
#include <lispb/schema/semantic_range.h>
#include <lispb/schema/type_definition_id.h>

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace lispb::schema {

struct ResolvedCase {
    ChildOccurrenceId child;
    EnumeratorId enumerator;
    std::uint64_t code;
};

struct TaggedUnionTypes {
    using Index = TaggedIndex<TypeDefinitionId, TypeDefinitionKind::tagged_union>;

    [[nodiscard]] auto append(ChildOccurrenceId tag_member, std::span<ResolvedCase const> values)
        -> TypeDefinitionId;
    [[nodiscard]] auto cases_of(TypeDefinitionId id) const -> std::span<ResolvedCase const>;

    IndexedColumn<ChildOccurrenceId, Index> tag;
    IndexedColumn<std::optional<std::uint32_t>, Index> bits;
    IndexedColumn<SemanticRange, Index> cases;
    std::vector<ResolvedCase> case_values;
};

}
