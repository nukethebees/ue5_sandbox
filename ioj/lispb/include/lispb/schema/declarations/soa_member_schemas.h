#pragma once

#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/schema_range.h>
#include <lispb/schema/type_expressions.h>

#include <cstdint>
#include <optional>

namespace lispb {

struct SoaMemberSchemas {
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
