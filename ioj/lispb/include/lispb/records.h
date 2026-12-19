#pragma once

#include <lispb/declaration_indices.h>
#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/record_fields.h>
#include <lispb/s7_field_options.h>
#include <lispb/s7_projection.h>
#include <lispb/schema_indices.h>
#include <lispb/schema_initializer.h>
#include <lispb/schema_range.h>
#include <lispb/type_expressions.h>

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace lispb {

enum class MemberVisibility : std::uint8_t { named, inline_members };

struct Records {
    using Indexing = TaggedIndex<TypeId, LanguageKeyword::record>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;

    using MemberIndexing = OneBasedIndex<RecordMemberId>;
    template <typename T>
    using MemberColumn = IndexedColumn<T, MemberIndexing>;

    auto members(TypeId id) const { return declaration_ids<RecordMemberId>(member_ranges[id]); }

    auto fields(RecordMemberId member) const {
        if (member_visibility[member] == MemberVisibility::inline_members) {
            return members(member_type.type(member));
        }

        return declaration_ids<RecordMemberId>({MemberIndexing::offset(member), 1});
    }

    auto arguments(TypeId id) const -> std::span<RecordArgument const> {
        auto const range{argument_ranges[id]};
        return std::span{argument_values}.subspan(range.offset, range.count);
    }

    Column<std::uint8_t> generate_member_names;
    Column<TypeId> accessor_enum;
    Column<ioj::IndexSpan> argument_ranges;
    std::vector<RecordArgument> argument_values;
    Column<std::optional<S7Projection>> s7_projection;
    Column<std::optional<std::uint64_t>> invalid_value;
    Column<std::uint8_t> packed;
    Column<lispb::LanguageKeyword> comparison;
    Column<ioj::IndexSpan> member_ranges;

    MemberColumn<StringId> member_name;
    TypeExpressions<MemberIndexing> member_type;
    MemberColumn<MemberVisibility> member_visibility;
    MemberColumn<StringId> member_accessor_key;
    MemberColumn<SchemaInitializer> member_initializer;
    MemberColumn<S7FieldOptions> member_s7;
};

}
