#pragma once

#include <lispb/declaration_indices.h>
#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/schema_indices.h>
#include <lispb/schema_range.h>
#include <lispb/type_expressions.h>

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace lispb {

struct TableColumn {
    std::string name;
    std::vector<SoaColumnId> path;
};

struct MaskDimension {
    StringId index_name;
    StringId extent;
};

struct Soas {
    using Indexing = TaggedIndex<TypeId, LanguageKeyword::table>;
    using ColumnIndexing = OneBasedIndex<SoaColumnId>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;
    template <typename T>
    using MemberColumn = IndexedColumn<T, ColumnIndexing>;

    [[nodiscard]] auto append_column() -> SoaColumnId;

    auto nested(SoaColumnId member) const -> TypeId {
        auto const ref{column_type[member]};
        auto const id{ref.type};
        return id.kind() == LanguageKeyword::table && ref.plain() ? id : TypeId{};
    }

    /* **************************************** */
    // Tables
    /* **************************************** */
    ListColumn<SoaColumnId, Indexing> members;
    Column<StringId> export_specifier;
    ListColumn<FunctionId, Indexing> functions;
    ListColumn<FunctionId, Indexing> mutable_view_functions;
    ListColumn<StringId, Indexing> using_declarations;
    TypeExpressions<Indexing> equivalent_type;
    Column<std::optional<StringId>> equivalent_constructor;
    Column<std::optional<StringId>> field_mask_name;
    Column<std::optional<StringId>> field_enum_name;
    ListColumn<FunctionId, Indexing> const_view_functions;

    /* **************************************** */
    // Resolved tables
    /* **************************************** */
    Column<std::map<StringId, SoaColumnId>> direct;
    Column<std::vector<TableColumn>> columns;
    Column<std::vector<SoaColumnId>> mask_members;
    Column<std::uint8_t> mapped;

    /* **************************************** */
    // Columns
    /* **************************************** */
    MemberColumn<StringId> column_name;
    TypeExpressions<ColumnIndexing> column_type;
    MemberColumn<std::optional<StringId>> column_equivalent_member;
    MemberColumn<std::uint8_t> column_equivalent_accessor;
    MemberColumn<std::uint8_t> column_mask_field;
    ListColumn<MaskDimension, ColumnIndexing> column_mask_dimensions;
};

}
