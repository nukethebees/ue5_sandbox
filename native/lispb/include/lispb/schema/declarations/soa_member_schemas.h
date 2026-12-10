#pragma once

#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/schema_range.h>
#include <lispb/schema/declarations/soa_member_kind.h>

#include <cstdint>
#include <optional>

namespace lispb::codegen {

struct SoaMemberSchemas {
    using Indexing = OneBasedIndex<SoaMemberId>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;

    [[nodiscard]] auto append() -> SoaMemberId;
    [[nodiscard]] auto index(SoaMemberId id) const -> std::uint32_t;
    void clear();

    Column<StringId> name;
    Column<SoaMemberKind> kind;
    Column<TypeRefId> type;
    Column<std::optional<StringId>> equivalent_member;
    Column<std::uint8_t> equivalent_accessor;
    Column<std::uint8_t> mask_field;
    Column<SchemaRange<SoaMaskDimensionId>> mask_dimensions;
    Column<std::optional<SemanticRelationId>> relationship;
};

}
