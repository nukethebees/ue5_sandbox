#pragma once

#include <ioj/index_span.h>
#include <ioj/strings.h>

#include <lispb/error_or.h>
#include <lispb/indices.h>
#include <lispb/type_id.h>

#include <cassert>
#include <ranges>
#include <string>
#include <utility>
#include <vector>

namespace lispb {

struct Soas {
    /* **************************************** */
    // Tables
    /* **************************************** */
    auto members(TypeId id) const {
        assert(id.kind() == TypeKind::Table);
        auto const range{member_ranges[id.table().value()]};
        return std::views::iota(range.start(), range.end());
    }

    auto visit_names(ioj::Strings const& strings,
                     TypeId table,
                     auto const& visit,
                     std::string const& prefix = {}) const -> DiagnosticId {
        using Result = DiagnosticId;
        for (auto member : members(table)) {
            auto name{prefix};
            ioj::StringDecodeBuffer buffer;
            name += strings.view(column_name[member], buffer);
            auto const type{column_type[member]};
            if (type.kind() == TypeKind::Table) {
                auto const child_prefix{name + "-"};
                RETURN_IF_ERROR(visit(std::move(name)));
                RETURN_IF_ERROR(visit_names(strings, type, visit, child_prefix));
            } else {
                RETURN_IF_ERROR(visit(std::move(name)));
            }
        }
        return {};
    }

    std::vector<ioj::IndexSpan> member_ranges;

    /* **************************************** */
    // Columns
    /* **************************************** */
    std::vector<StringId> column_name;
    std::vector<TypeId> column_type;
};

}
