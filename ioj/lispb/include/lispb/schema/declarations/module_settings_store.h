#pragma once

#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/schema_range.h>

#include <optional>
#include <string>
#include <string_view>

namespace lispb {

auto module_include_path(std::string_view header) -> std::string;

struct ModuleSettingsStore {
    using Indexing = OneBasedIndex<ModuleSettingsId>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;

    [[nodiscard]] auto append() -> ModuleSettingsId;

    Column<StringId> name;
    Column<StringId> header;
    Column<std::optional<StringId>> source;
    Column<std::optional<StringId>> namespace_name;
    ListColumn<StringId, Indexing> prelude_lines;
    ListColumn<StringId, Indexing> epilogue_lines;
};

}
