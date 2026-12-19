#pragma once

#include <ioj/index_span.h>

#include <lispb/error_or.h>
#include <lispb/indices.h>
#include <lispb/s7_export_flags.h>
#include <lispb/s7_field_flags.h>
#include <lispb/schema_indices.h>
#include <lispb/schema_initializer.h>
#include <lispb/schema_range.h>

#include <cstdint>
#include <optional>
#include <ranges>
#include <string>
#include <vector>

namespace lispb {
class Strings;
class TypeGraph;

auto scheme_field_name(Strings const& strings, StringId name) -> std::string;

struct S7Exports {
    auto find(TypeId type) const -> std::optional<std::uint32_t>;
    auto tag(Strings const& strings, TypeGraph const& graph, std::uint32_t row) const
        -> std::string;
    auto fields(std::uint32_t row) const {
        auto const range{field_ranges[row]};
        return std::views::iota(range.start(), range.end());
    }

    StringId constructors_path{};

    std::vector<TypeId> types;
    std::vector<StringId> tags;
    std::vector<S7ExportFlags> flags;
    std::vector<ioj::IndexSpan> field_ranges;
    ListColumn<StringId> reader_includes;

    std::vector<std::uint32_t> field_member;
    std::vector<S7FieldFlags> field_flags;
    std::vector<SchemaInitializer> field_minimum;
    std::vector<SchemaInitializer> field_maximum;

    InitializerValues bounds;
};

auto scheme_constructors(Diagnostics& diagnostics, TypeGraph const& graph, S7Exports const& exports)
    -> ErrorOr<std::string>;
}
