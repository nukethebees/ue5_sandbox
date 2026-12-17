#pragma once

#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/module_handle.h>
#include <lispb/schema/declarations/schema_range.h>
#include <lispb/syntax/source_span.h>

namespace lispb {

struct SettingsModuleSchemas {
    using Indexing = TaggedIndex<ModuleHandle, LanguageKeyword::settings_module>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;

    [[nodiscard]] auto append() -> ModuleHandle;

    Column<ModuleSettingsId> settings;
    Column<SourceSpan> span;
    Column<StringId> state_name;
    Column<ModuleSettingsId> storage_module;
    Column<StringId> export_specifier;
    Column<SchemaRange<SettingCategoryId>> categories;
    Column<SchemaRange<SettingId>> settings_list;
};

}
