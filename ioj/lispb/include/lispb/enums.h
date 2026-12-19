#pragma once

#include <ioj/min_max.h>

#include <lispb/declaration_indices.h>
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

    auto spelling(EnumeratorId value) const -> StringId {
        auto const serialized{enumerator_serialized_name[value]};
        return serialized.value ? serialized : enumerator_name[value];
    }

    auto distinct_members(TypeId id, StringId group) const -> std::vector<EnumeratorId>;

    auto values(TypeId id) const { return declaration_ids<EnumeratorId>(value_ranges[id]); }

    template <typename T>
    using Column = IndexedColumn<T, Indexing>;

    Column<ioj::IndexSpan> value_ranges;
    Column<std::optional<StringId>> description;
    Column<std::uint8_t> enum_array;
    Column<std::uint8_t> signedness;
    Column<std::optional<ioj::MinMax<std::uint64_t>>> contiguous;
    ListColumn<LanguageKeyword, Indexing> helpers;

    EnumeratorColumn<StringId> enumerator_name;
    EnumeratorColumn<SignedMagnitude> enumerator_code;
    EnumeratorColumn<StringId> enumerator_display_name;
    EnumeratorColumn<StringId> enumerator_serialized_name;
    ListColumn<StringId, EnumeratorIndexing> enumerator_groups;

    ListColumn<StringId, Indexing> contiguous_groups;
};

}
