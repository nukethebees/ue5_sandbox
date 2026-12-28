#pragma once

#include <ioj/index_span.h>
#include <ioj/linear_set.h>

#include <lispb/error_or.h>
#include <lispb/indices.h>
#include <lispb/initializer.h>
#include <lispb/s7_export_flags.h>
#include <lispb/s7_field_flags.h>
#include <lispb/semantic_range.h>
#include <lispb/type_id.h>

#include <cstdint>
#include <optional>
#include <ranges>
#include <string>
#include <vector>

namespace lispb {
class TypeGraph;

struct S7Exports {
    auto find(TypeId type) const -> std::optional<std::uint32_t>;
    auto fields(std::uint32_t row) const {
        auto const range{field_ranges[row]};
        return std::views::iota(range.start(), range.end());
    }

    std::vector<StringId> constructor_paths;
    std::vector<ioj::IndexSpan> constructor_ranges;

    std::vector<TypeId> types;
    std::vector<S7ExportFlags> flags;
    std::vector<ioj::IndexSpan> field_ranges;
    ListColumn<StringId> reader_includes;

    std::vector<std::uint32_t> field_member;
    std::vector<S7FieldFlags> field_flags;
    std::vector<Initializer> field_minimum;
    std::vector<Initializer> field_maximum;

    InitializerValues bounds;
};

auto scheme_constructors(Diagnostics& diagnostics,
                         Strings const& strings,
                         TypeGraph const& graph,
                         S7Exports const& exports,
                         ioj::IndexSpan range,
                         ioj::LinearSet<StringId>& tags) -> ErrorOr<std::string>;
}
