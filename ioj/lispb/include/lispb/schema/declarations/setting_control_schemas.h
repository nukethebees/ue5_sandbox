#pragma once

#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/schema/declarations/indices.h>

#include <optional>

namespace lispb {

struct SettingControlSchemas {
    using Indexing = OneBasedIndex<SettingControlId>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;

    [[nodiscard]] auto append() -> SettingControlId;
    [[nodiscard]] auto index(SettingControlId id) const -> std::uint32_t;
    void clear();

    Column<lispb::LanguageKeyword> kind;
    Column<std::optional<StringId>> options_provider;
    Column<std::optional<StringId>> availability_provider;
    Column<std::optional<double>> minimum;
    Column<std::optional<double>> maximum;
    Column<std::optional<double>> step;
    Column<std::optional<StringId>> custom_row;
};

}
