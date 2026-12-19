#pragma once

#include <lispb/declaration_indices.h>
#include <lispb/error_or.h>
#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/schema_indices.h>
#include <lispb/schema_range.h>
#include <lispb/strings.h>
#include <lispb/type_expressions.h>

#include <cstdint>
#include <string>

namespace lispb {

struct Soas {
    using Indexing = TaggedIndex<TypeId, LanguageKeyword::table>;
    using ColumnIndexing = OneBasedIndex<SoaColumnId>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;
    template <typename T>
    using MemberColumn = IndexedColumn<T, ColumnIndexing>;

    [[nodiscard]] auto append_column() -> SoaColumnId;

    auto nested(SoaColumnId member) const -> TypeId {
        auto const ref{column_type[member]};
        auto const id{ref.type};
        return id.kind() == LanguageKeyword::table && ref.plain() ? id : TypeId{};
    }

    /* **************************************** */
    // Tables
    /* **************************************** */
    auto members(TypeId id) const { return declaration_ids<SoaColumnId>(member_ranges[id]); }

    auto visit_names(Strings const& strings,
                     TypeId table,
                     auto const& visit,
                     std::string const& prefix = {}) const -> DiagnosticId {
        using Result = DiagnosticId;
        for (auto member : members(table)) {
            auto name{prefix};
            name += strings.view(column_name[member]);
            auto const child{nested(member)};
            RETURN_IF_ERROR(visit(name, member, child));
            if (is_valid(child)) {
                RETURN_IF_ERROR(visit_names(strings, child, visit, name + "_"));
            }
        }
        return {};
    }

    Column<ioj::IndexSpan> member_ranges;
    TypeExpressions<Indexing> equivalent_type;

    /* **************************************** */
    // Columns
    /* **************************************** */
    MemberColumn<StringId> column_name;
    TypeExpressions<ColumnIndexing> column_type;
    MemberColumn<StringId> column_equivalent_member;
    MemberColumn<std::uint8_t> column_equivalent_accessor;
};

}
