#pragma once

#include <ioj/min_max.h>

#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/schema_range.h>
#include <lispb/schema/enum_signedness.h>
#include <lispb/schema/indices.h>
#include <lispb/signed_magnitude.h>

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <vector>

namespace lispb {

struct EnumGroup {
    StringId name;
    std::vector<std::size_t> ordered;
    std::vector<std::size_t> distinct;
    std::uint8_t known{1};
};

struct EnumIndex {
    std::vector<std::optional<SignedMagnitude>> codes;
    std::map<StringId, std::size_t> by_name;
    std::vector<EnumGroup> groups;
    std::map<StringId, ioj::MinMax<std::size_t>> ranges;
    std::vector<EnumeratorId> dense;
    std::set<SignedMagnitude> live;
    std::vector<bool> live_ordinals;
    std::uint8_t unique_codes{};
    std::uint8_t nonnegative{};
    EnumeratorId first;
    EnumeratorId last;
    std::uint8_t known{1};
};

struct EnumSchemas {
    using Indexing = TaggedIndex<TypeId, LanguageKeyword::enum_>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;

    Column<std::optional<StringId>> description;
    ListColumn<EnumeratorId, Indexing> values;
    Column<EnumeratorId> count_value;
    Column<std::optional<std::uint8_t>> width;
    Column<EnumIndex> indices;
    Column<std::optional<SignedMagnitude>> minimum_value;
    Column<std::optional<SignedMagnitude>> largest;
    // Includes sentinels, excludes count. Gaps and negative codes have no range.
    Column<std::optional<ioj::MinMax<std::uint64_t>>> contiguous;
    Column<EnumSignedness> signedness;
    Column<std::uint8_t> enum_array;
    ListColumn<lispb::LanguageKeyword, Indexing> helpers;

    auto non_count_values(TypeId id) const -> std::span<EnumeratorId const> {
        auto const all{values[id]};
        return count_value[id].value ? all.first(all.size() - 1) : all;
    }
};

}
