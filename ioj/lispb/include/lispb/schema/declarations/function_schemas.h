#pragma once
#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/schema_range.h>
#include <lispb/syntax/indices.h>

#include <cstdint>
#include <optional>

namespace lispb {

struct FunctionSchemas {
    using Indexing = OneBasedIndex<FunctionSchemaId>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;

    [[nodiscard]] auto append() -> FunctionSchemaId;

    Column<StringId> name;
    Column<std::optional<StringId>> target_name;
    Column<std::optional<LanguageKeyword>> access;
    Column<TypeRefId> return_type;
    ListColumn<ParameterId, Indexing> parameters;
    ListColumn<StringId, Indexing> body_lines;
    Column<std::optional<std::vector<StringId>>> append_columns;
    ListColumn<TypeId, Indexing> dependencies;
    Column<std::optional<TypeRefId>> trailing_return_type;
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
