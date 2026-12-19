#pragma once

#include <ioj/index_span.h>

#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/s7_field_options.h>
#include <lispb/s7_projection.h>
#include <lispb/schema_indices.h>
#include <lispb/schema_initializer.h>
#include <lispb/type_expressions.h>

#include <cassert>
#include <cstdint>
#include <optional>
#include <ranges>
#include <vector>

namespace lispb {

enum class MemberVisibility : std::uint8_t { named, inline_members };

struct Records {
    auto members(TypeId id) const {
        assert(id.kind() == LanguageKeyword::record);
        auto const range{member_ranges[id.index()]};
        return std::views::iota(range.start(), range.end());
    }

    auto fields(std::uint32_t member) const {
        if (member_visibility[member] == MemberVisibility::inline_members) {
            return members(member_type.type(member));
        }

        return std::views::iota(member, member + 1);
    }

    std::vector<std::uint8_t> generate_member_names;
    std::vector<TypeId> accessor_enum;
    std::vector<std::optional<S7Projection>> s7_projection;
    std::vector<std::optional<std::uint64_t>> invalid_value;
    std::vector<std::uint8_t> packed;
    std::vector<lispb::LanguageKeyword> comparison;
    std::vector<ioj::IndexSpan> member_ranges;

    std::vector<StringId> member_name;
    TypeExpressions member_type;
    std::vector<MemberVisibility> member_visibility;
    std::vector<StringId> member_accessor_key;
    std::vector<SchemaInitializer> member_initializer;
    std::vector<S7FieldOptions> member_s7;
};

}
