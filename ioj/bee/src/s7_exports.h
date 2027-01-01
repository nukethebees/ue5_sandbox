#pragma once

#include <ioj/index_span.h>
#include <ioj/linear_set.h>
#include <ioj/strings.h>
#include <ioj/virtual_array.h>

#include <bee/error_or.h>
#include <bee/indices.h>
#include <bee/s7_export_flags.h>
#include <bee/semantic_range.h>
#include <bee/type_id.h>

#include <cstdint>
#include <optional>
#include <string>

namespace bee {
class TypeGraph;

struct S7Exports {
    auto find(TypeId type) const -> std::optional<std::uint32_t>;

    ioj::VirtualArray<StringId> constructor_paths;
    ioj::VirtualArray<ioj::IndexSpan> constructor_ranges;

    ioj::VirtualArray<TypeId> types;
    ioj::VirtualArray<S7ExportFlags> flags;
    ListColumn<StringId> reader_includes;
    ListColumn<std::uint32_t> allows_none;
};

auto scheme_constructors(Diagnostics& diagnostics,
                         ioj::Strings const& strings,
                         TypeGraph const& graph,
                         S7Exports const& exports,
                         ioj::IndexSpan range,
                         ioj::LinearSet<StringId>& tags) -> ErrorOr<std::string>;
}
