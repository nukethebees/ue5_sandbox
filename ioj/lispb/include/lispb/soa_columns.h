#pragma once

#include <lispb/declaration_indices.h>
#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/schema_range.h>
#include <lispb/semantic_indices.h>
#include <lispb/type_expressions.h>

#include <cstdint>
#include <optional>

namespace lispb {

struct SoaColumns {
    using Indexing = OneBasedIndex<SoaColumnId>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;

    [[nodiscard]] auto append() -> SoaColumnId;

    Column<StringId> name;
    TypeExpressions<Indexing> type;
    Column<std::optional<StringId>> equivalent_member;
    Column<std::uint8_t> equivalent_accessor;
    Column<std::uint8_t> mask_field;
    ListColumn<SoaMaskDimensionId, Indexing> mask_dimensions;
    Column<std::optional<SemanticRelationId>> relationship;
};

}
