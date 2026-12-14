#pragma once

#include <lispb/indexed_column.h>
#include <lispb/language_keyword.h>
#include <lispb/schema/declarations/indices.h>

#include <optional>

namespace lispb {

struct SemanticRelationSchemas {
    using Indexing = OneBasedIndex<SemanticRelationId>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;

    [[nodiscard]] auto append() -> SemanticRelationId;
    [[nodiscard]] auto index(SemanticRelationId id) const -> std::uint32_t;
    void clear();

    Column<lispb::LanguageKeyword> kind;
    Column<TypeRefId> target;
    Column<std::optional<lispb::LanguageKeyword>> unit;
};

}
