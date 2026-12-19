#pragma once
#include <lispb/declaration_indices.h>
#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/schema_indices.h>
#include <lispb/schema_initializer.h>
#include <lispb/schema_range.h>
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
    using ParameterIndexing = OneBasedIndex<ParameterId>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;
    template <typename T>
    using ParameterColumn = IndexedColumn<T, ParameterIndexing>;

    [[nodiscard]] auto append() -> FunctionId;
    [[nodiscard]] auto append_parameter() -> ParameterId;

    Column<StringId> name;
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

    TypeExpressions<ParameterIndexing> parameter_type;
    ParameterColumn<StringId> parameter_name;
    ParameterColumn<std::optional<SchemaInitializer>> parameter_default_value;
    ParameterColumn<bool> parameter_is_pack;
};

}
