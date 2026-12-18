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

struct Soas {
    using Indexing = TaggedIndex<TypeId, LanguageKeyword::table>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;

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

    Column<std::map<StringId, SoaColumnId>> direct;
    Column<std::vector<TableColumn>> columns;
    Column<std::vector<SoaColumnId>> mask_members;
    Column<std::uint8_t> mapped;
};

}
