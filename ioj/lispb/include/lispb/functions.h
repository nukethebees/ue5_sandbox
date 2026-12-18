#pragma once
#include <lispb/declaration_indices.h>
#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/schema_indices.h>
#include <lispb/schema_range.h>
#include <lispb/semantic_indices.h>
#include <lispb/syntax_indices.h>
#include <lispb/type_expressions.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace lispb {

struct ColumnReference {
    std::size_t begin;
    std::size_t end;
    std::vector<SoaColumnId> path;
};

struct Functions {
    using Indexing = OneBasedIndex<FunctionId>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;

    [[nodiscard]] auto append() -> FunctionId;

    Column<StringId> name;
    Column<std::optional<StringId>> target_name;
    Column<std::optional<LanguageKeyword>> access;
    TypeExpressions<Indexing> return_type;
    ListColumn<ParameterId, Indexing> parameters;
    ListColumn<StringId, Indexing> body_lines;
    Column<std::optional<std::vector<SoaColumnId>>> append_columns;
    Column<std::vector<ColumnReference>> columns;
    ListColumn<TypeId, Indexing> dependencies;
    TypeExpressions<Indexing> trailing_return_type;
    Column<std::uint8_t> is_const;
    Column<std::uint8_t> is_noexcept;
    Column<std::uint8_t> is_static;
    Column<std::uint8_t> is_inline;
    Column<std::uint8_t> definition_in_source;
    Column<std::optional<StringId>> template_parameters;
    Column<std::optional<StringId>> requires_clause;
    Column<std::uint8_t> is_constexpr;
    Column<std::uint8_t> is_nodiscard;
};

}
