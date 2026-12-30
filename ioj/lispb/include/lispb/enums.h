#pragma once

#include <ioj/index_span.h>
#include <ioj/min_max.h>
#include <ioj/virtual_array.h>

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
    auto spelling(std::uint32_t value) const -> StringId {
        auto const serialized{enumerator_serialized_name[value]};
        return serialized != StringId{} ? serialized : enumerator_name[value];
    }

    auto distinct_members(TypeId id, StringId group) const -> std::vector<std::uint32_t>;

    auto values(TypeId id) const {
        assert(id.kind() == TypeKind::Enumeration);
        auto const range{value_ranges[id.enumeration().value()]};
        return std::views::iota(range.start(), range.end());
    }

    ioj::VirtualArray<ioj::IndexSpan> value_ranges;
    ioj::VirtualArray<std::optional<StringId>> description;
    ioj::VirtualArray<std::uint8_t> enum_array;
    ioj::VirtualArray<std::uint8_t> signedness;
    ioj::VirtualArray<std::optional<ioj::MinMax<std::uint64_t>>> contiguous;
    ListColumn<LanguageKeyword> helpers;
    ListColumn<StringId> contiguous_groups;

    ioj::VirtualArray<StringId> enumerator_name;
    ioj::VirtualArray<SignedMagnitude> enumerator_code;
    ioj::VirtualArray<StringId> enumerator_display_name;
    ioj::VirtualArray<StringId> enumerator_serialized_name;
    ListColumn<StringId> enumerator_groups;
};

}
