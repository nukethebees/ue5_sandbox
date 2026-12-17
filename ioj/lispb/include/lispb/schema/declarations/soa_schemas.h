#pragma once

#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/schema_range.h>
#include <lispb/schema/indices.h>

#include <cstdint>
#include <optional>

namespace lispb {

struct SoaSchemas {
    using Indexing = TaggedIndex<TypeId, LanguageKeyword::table>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;

    [[nodiscard]] auto append() -> TypeId;

    Column<StringId> name;
    ListColumn<SoaColumnId, Indexing> members;
    Column<StringId> export_specifier;
    ListColumn<FunctionSchemaId, Indexing> functions;
    ListColumn<FunctionSchemaId, Indexing> mutable_view_functions;
    ListColumn<StringId, Indexing> using_declarations;
    Column<std::optional<TypeRefId>> equivalent_type;
    Column<std::optional<StringId>> equivalent_constructor;
    Column<std::optional<StringId>> field_mask_name;
    Column<std::optional<StringId>> field_enum_name;
    ListColumn<FunctionSchemaId, Indexing> const_view_functions;
};

}
