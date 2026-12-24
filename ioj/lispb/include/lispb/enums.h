#pragma once

#include <ioj/index_span.h>
#include <ioj/min_max.h>

#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/semantic_range.h>
#include <lispb/signed_magnitude.h>
#include <lispb/type_id.h>

#include <cassert>
#include <cstdint>
#include <optional>
#include <ranges>
#include <vector>

namespace lispb {

struct Enums {
    [[nodiscard]] auto append_enumerator() -> std::uint32_t;

    auto spelling(std::uint32_t value) const -> StringId {
        auto const serialized{enumerator_serialized_name[value]};
        return serialized.value ? serialized : enumerator_name[value];
    }

    auto distinct_members(TypeId id, StringId group) const -> std::vector<std::uint32_t>;

    auto values(TypeId id) const {
        assert(id.kind() == TypeKind::Enumeration);
        auto const range{value_ranges[id.enumeration().value()]};
        return std::views::iota(range.start(), range.end());
    }

    std::vector<ioj::IndexSpan> value_ranges;
    std::vector<std::optional<StringId>> description;
    std::vector<std::uint8_t> enum_array;
    std::vector<std::uint8_t> signedness;
    std::vector<std::optional<ioj::MinMax<std::uint64_t>>> contiguous;
    ListColumn<LanguageKeyword> helpers;
    ListColumn<StringId> contiguous_groups;

    std::vector<StringId> enumerator_name;
    std::vector<SignedMagnitude> enumerator_code;
    std::vector<StringId> enumerator_display_name;
    std::vector<StringId> enumerator_serialized_name;
    ListColumn<StringId> enumerator_groups;
};

}
