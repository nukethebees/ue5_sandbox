#pragma once

#include <lispb/declaration_indices.h>
#include <lispb/enum_tables.h>
#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/schema_indices.h>
#include <lispb/schema_range.h>
#include <lispb/signed_magnitude.h>

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace lispb {

struct Enums {
    using Indexing = TaggedIndex<TypeId, LanguageKeyword::enum_>;
    using EnumeratorIndexing = OneBasedIndex<EnumeratorId>;
    template <typename T>
    using EnumeratorColumn = IndexedColumn<T, EnumeratorIndexing>;

    [[nodiscard]] auto append_enumerator() -> EnumeratorId;

    auto distinct_members(TypeId id, StringId group) const -> std::vector<EnumeratorId>;

    EnumMetadata metadata;

    auto values(TypeId id) const { return declaration_ids<EnumeratorId>(value_ranges[id]); }

    IndexedColumn<ioj::IndexSpan, Indexing> value_ranges;
    ListColumn<LanguageKeyword, Indexing> helpers;

    EnumeratorColumn<StringId> enumerator_name;
    EnumeratorColumn<SignedMagnitude> enumerator_code;
    EnumeratorColumn<std::optional<StringId>> enumerator_display_name;
    EnumeratorColumn<std::optional<StringId>> enumerator_serialized_name;
    ListColumn<StringId, EnumeratorIndexing> enumerator_groups;

    ListColumn<StringId, Indexing> contiguous_groups;
};

}
