#pragma once

#include <ioj/index_span.h>
#include <ioj/virtual_array.h>

#include <lispb/constant_id.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/semantic_range.h>
#include <lispb/type_id.h>

#include <cassert>
#include <cstdint>
#include <optional>
#include <ranges>

namespace lispb {

enum class MemberDefault : std::uint8_t { Inherited, Explicit, Uninitialised };

struct Records {
    auto members(TypeId id) const {
        assert(id.kind() == TypeKind::Record);
        auto const range{member_ranges[id.record().value()]};
        return std::views::iota(range.start(), range.end());
    }

    ioj::VirtualArray<std::uint8_t> generate_member_names;
    ioj::VirtualArray<std::optional<TypeId>> accessor_enum;
    ioj::VirtualArray<std::optional<std::uint64_t>> invalid_value;
    ioj::VirtualArray<std::uint8_t> packed;
    ioj::VirtualArray<lispb::LanguageKeyword> comparison;
    ioj::VirtualArray<ioj::IndexSpan> member_ranges;
    ListColumn<std::uint32_t> constructor_subset;

    ioj::VirtualArray<StringId> member_name;
    ioj::VirtualArray<TypeId> member_type;
    ioj::VirtualArray<StringId> member_accessor_key;
    ioj::VirtualArray<ConstantId> member_default;
    ioj::VirtualArray<MemberDefault> member_default_policy;
};

}
