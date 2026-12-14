#pragma once

#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/schema/declarations/declaration_handle.h>
#include <lispb/schema/declarations/declaration_kind.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/schema_range.h>

#include <cstdint>

namespace lispb {

struct FacadeSchemas {
    using Indexing = TaggedIndex<DeclarationHandle, DeclarationKind::facade>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;

    [[nodiscard]] auto append() -> DeclarationHandle;
    [[nodiscard]] auto index(DeclarationHandle id) const -> std::uint32_t;
    void clear();

    Column<StringId> name;
    Column<TypeRefId> target_type;
    Column<StringId> target_member_name;
    Column<SchemaRange<FacadeMethodId>> methods;
    Column<SchemaRange<StringId>> validation_lines;
    Column<SchemaRange<StringId>> validation_dependencies;
    Column<StringId> export_specifier;
    Column<lispb::LanguageKeyword> bind_access;
    Column<lispb::LanguageKeyword> method_access;
    Column<lispb::LanguageKeyword> target_access;
    Column<SchemaRange<StringId>> friends;
    Column<lispb::LanguageKeyword> friend_kind;
    Column<std::uint8_t> definitions_in_source;
    Column<std::uint8_t> reference_target;
};

}
