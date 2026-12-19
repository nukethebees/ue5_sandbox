#pragma once

#include <ioj/min_max.h>

#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/schema_indices.h>
#include <lispb/schema_range.h>
#include <lispb/signed_magnitude.h>

#include <cstdint>
#include <optional>
#include <ranges>
#include <vector>

namespace lispb {

struct Enums {
    using Indexing = TaggedIndex<TypeId, LanguageKeyword::enum_>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;

    [[nodiscard]] auto append_enumerator() -> std::uint32_t;

    auto spelling(std::uint32_t value) const -> StringId {
        auto const serialized{enumerator_serialized_name[value]};
        return serialized.value ? serialized : enumerator_name[value];
    }

    auto distinct_members(TypeId id, StringId group) const -> std::vector<std::uint32_t>;

    auto values(TypeId id) const {
        auto const range{value_ranges[id]};
        return std::views::iota(range.start(), range.end());
    }

    Column<ioj::IndexSpan> value_ranges;
    Column<std::optional<StringId>> description;
    Column<std::uint8_t> enum_array;
    Column<std::uint8_t> signedness;
    Column<std::optional<ioj::MinMax<std::uint64_t>>> contiguous;
    ListColumn<LanguageKeyword> helpers;
    ListColumn<StringId> contiguous_groups;

    std::vector<StringId> enumerator_name;
    std::vector<SignedMagnitude> enumerator_code;
    std::vector<StringId> enumerator_display_name;
    std::vector<StringId> enumerator_serialized_name;
    ListColumn<StringId> enumerator_groups;
};

}
