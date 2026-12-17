#pragma once

#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/schema/declarations/declaration_handle.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/module_handle.h>
#include <lispb/schema/declarations/schema_range.h>

namespace lispb {

struct OutputGroups {

    using Indexing = TaggedIndex<ModuleHandle, LanguageKeyword::export_cpp>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;

    [[nodiscard]] auto append() -> ModuleHandle;

    Column<ModuleSettingsId> settings;
    Column<SchemaRange<DeclarationHandle>> declarations;
};

}
