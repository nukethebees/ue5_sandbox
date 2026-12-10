#pragma once

#include <lispb/indexed_column.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/semantic_relation_kind.h>
#include <lispb/schema/declarations/semantic_relation_unit.h>

#include <optional>

namespace lispb::codegen {

struct SemanticRelationSchemas {
    using Indexing = OneBasedIndex<SemanticRelationId>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;

    [[nodiscard]] auto append() -> SemanticRelationId;
    [[nodiscard]] auto index(SemanticRelationId id) const -> std::uint32_t;
    void clear();

    Column<SemanticRelationKind> kind;
    Column<TypeRefId> target;
    Column<std::optional<SemanticRelationUnit>> unit;
};

}
