#pragma once
#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/schema_range.h>
#include <lispb/schema/indices.h>
#include <lispb/syntax/indices.h>

#include <cstdint>

namespace lispb {

struct FacadeSchemas {
    using Indexing = TaggedIndex<TypeId, LanguageKeyword::facade>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;

    [[nodiscard]] auto append() -> TypeId;

    Column<StringId> name;
    Column<TypeRefId> target_type;
    Column<StringId> target_member_name;
    ListColumn<FunctionSchemaId, Indexing> methods;
    ListColumn<StringId, Indexing> validation_lines;
    ListColumn<TypeId, Indexing> validation_dependencies;
    Column<StringId> export_specifier;
    Column<lispb::LanguageKeyword> bind_access;
    Column<lispb::LanguageKeyword> method_access;
    Column<lispb::LanguageKeyword> target_access;
    ListColumn<StringId, Indexing> friends;
    Column<lispb::LanguageKeyword> friend_kind;
    Column<std::uint8_t> definitions_in_source;
    Column<std::uint8_t> reference_target;
};

}
