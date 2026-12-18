#pragma once

#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/semantic_indices.h>
#include <lispb/source_span.h>

#include <optional>

namespace lispb {

struct Settings {
    using Indexing = OneBasedIndex<SettingId>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;

    [[nodiscard]] auto append() -> SettingId;

    Column<SourceSpan> span;
    Column<StringId> name;
    Column<StringId> label;
    Column<std::optional<StringId>> tooltip;
    Column<StringId> category;
    Column<lispb::LanguageKeyword> device;
    Column<SettingControlId> control;
};

}
