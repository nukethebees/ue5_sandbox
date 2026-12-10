#pragma once

#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/module_handle.h>
#include <lispb/schema/declarations/module_kind.h>
#include <lispb/schema/declarations/schema_range.h>

namespace lispb::codegen {

struct SettingsModuleSchemas {
    using Indexing = TaggedIndex<ModuleHandle, ModuleKind::settings>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;

    [[nodiscard]] auto append() -> ModuleHandle;
    [[nodiscard]] auto index(ModuleHandle id) const -> std::uint32_t;
    void clear();

    Column<ModuleSettingsId> settings;
    Column<StringId> state_name;
    Column<ModuleSettingsId> storage_module;
    Column<StringId> export_specifier;
    Column<SchemaRange<SettingCategoryId>> categories;
    Column<SchemaRange<SettingId>> settings_list;
};

}
