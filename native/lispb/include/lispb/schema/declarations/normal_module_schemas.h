#pragma once

#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/schema/declarations/declaration_handle.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/module_handle.h>
#include <lispb/schema/declarations/module_kind.h>
#include <lispb/schema/declarations/schema_range.h>

#include <optional>
#include <string>
#include <vector>

namespace lispb {

struct LinkedTable {
    std::string name;
    TypeRefId type;
    TypeRefId row;
    std::string reverse;
    enum class Layout { Dense, External, Blocked, Indexed } layout;
};

struct LinkedCategory {
    std::string name;
    std::vector<std::size_t> tables;
};

struct LinkedTables {
    std::string name;
    TypeRefId key;
    std::string category;
    std::string index;
    std::vector<LinkedTable> tables;
    std::vector<LinkedCategory> categories;
};

struct NormalModuleSchemas {

    using Indexing = TaggedIndex<ModuleHandle, ModuleKind::normal>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;

    [[nodiscard]] auto append() -> ModuleHandle;
    [[nodiscard]] auto index(ModuleHandle id) const -> std::uint32_t;
    void clear();

    Column<LinkedTables> links;
    Column<ModuleSettingsId> settings;
    Column<SchemaRange<DeclarationHandle>> declarations;
    Column<std::uint8_t> s7_constructors;
};

}
