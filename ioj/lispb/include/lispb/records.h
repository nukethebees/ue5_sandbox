#pragma once

#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/s7_field_options.h>
#include <lispb/s7_projection.h>
#include <lispb/schema_indices.h>
#include <lispb/schema_initializer.h>
#include <lispb/schema_range.h>
#include <lispb/type_expressions.h>

#include <cstdint>
#include <optional>
#include <ranges>
#include <vector>

namespace lispb {

enum class MemberVisibility : std::uint8_t { named, inline_members };

struct Records {
    using Indexing = TaggedIndex<TypeId, LanguageKeyword::record>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;

    auto members(TypeId id) const {
        auto const range{member_ranges[id]};
        return std::views::iota(range.start(), range.end());
    }

    auto fields(std::uint32_t member) const {
        if (member_visibility[member] == MemberVisibility::inline_members) {
            return members(member_type.type(member));
        }

        return std::views::iota(member, member + 1);
    }

    Column<std::uint8_t> generate_member_names;
    Column<TypeId> accessor_enum;
    Column<std::optional<S7Projection>> s7_projection;
    Column<std::optional<std::uint64_t>> invalid_value;
    Column<std::uint8_t> packed;
    Column<lispb::LanguageKeyword> comparison;
    Column<ioj::IndexSpan> member_ranges;

    std::vector<StringId> member_name;
    TypeExpressions member_type;
    std::vector<MemberVisibility> member_visibility;
    std::vector<StringId> member_accessor_key;
    std::vector<SchemaInitializer> member_initializer;
    std::vector<S7FieldOptions> member_s7;
};

}
