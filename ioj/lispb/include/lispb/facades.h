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

#include <cstdint>

namespace lispb {

struct Facades {
    using Indexing = TaggedIndex<TypeId, LanguageKeyword::facade>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;

    TypeExpressions<Indexing> target_type;
    Column<StringId> target_member_name;
    ListColumn<FunctionId, Indexing> methods;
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
