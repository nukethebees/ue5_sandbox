#pragma once

#include <ioj/index_span.h>

#include <lispb/constant_id.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/semantic_range.h>
#include <lispb/type_id.h>

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <ranges>
#include <vector>

namespace lispb {

enum class MemberDefault : std::uint8_t { Inherited, Explicit, Uninitialised };

struct Records {
    auto members(TypeId id) const {
        assert(id.kind() == TypeKind::Record);
        auto const range{member_ranges[id.record().value()]};
        return std::views::iota(range.start(), range.end());
    }

    auto constructor_member(TypeId id, std::size_t arity, std::uint32_t argument) const
        -> std::uint32_t {
        assert(id.kind() == TypeKind::Record && argument < arity);
        auto const row{id.record().value()};
        auto const range{member_ranges[row]};
        return arity == range.count ? range.start() + argument : constructor_subset[row][argument];
    }

    std::vector<std::uint8_t> generate_member_names;
    std::vector<std::optional<TypeId>> accessor_enum;
    std::vector<std::optional<std::uint64_t>> invalid_value;
    std::vector<std::uint8_t> packed;
    std::vector<lispb::LanguageKeyword> comparison;
    std::vector<ioj::IndexSpan> member_ranges;
    ListColumn<std::uint32_t> constructor_subset;

    std::vector<StringId> member_name;
    std::vector<TypeId> member_type;
    std::vector<StringId> member_accessor_key;
    std::vector<ConstantId> member_default;
    std::vector<MemberDefault> member_default_policy;
};

}
