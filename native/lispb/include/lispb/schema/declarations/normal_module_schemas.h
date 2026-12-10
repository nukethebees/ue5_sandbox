#pragma once

#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/schema/declarations/declaration_handle.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/module_handle.h>
#include <lispb/schema/declarations/module_kind.h>
#include <lispb/schema/declarations/schema_range.h>

#include <optional>

namespace lispb::codegen {

struct NormalModuleSchemas {
    using Indexing = TaggedIndex<ModuleHandle, ModuleKind::normal>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;

    [[nodiscard]] auto append() -> ModuleHandle;
    [[nodiscard]] auto index(ModuleHandle id) const -> std::uint32_t;
    void clear();

    Column<ModuleSettingsId> settings;
    Column<SchemaRange<DeclarationHandle>> declarations;
    Column<std::uint8_t> s7_constructors;
};

}
