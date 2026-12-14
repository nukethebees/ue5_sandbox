#pragma once

#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/schema/declarations/indices.h>

#include <optional>

namespace lispb {

struct SettingSchemas {
    using Indexing = OneBasedIndex<SettingId>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;

    [[nodiscard]] auto append() -> SettingId;
    [[nodiscard]] auto index(SettingId id) const -> std::uint32_t;
    void clear();

    Column<StringId> name;
    Column<StringId> label;
    Column<std::optional<StringId>> tooltip;
    Column<StringId> category;
    Column<std::optional<StringId>> packed_storage;
    Column<TypeRefId> value_type;
    Column<lispb::LanguageKeyword> device;
    Column<SettingControlId> control;
};

}
