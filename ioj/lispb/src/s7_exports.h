#pragma once

#include <ioj/index_span.h>
#include <ioj/linear_set.h>
#include <ioj/string_id.h>

#include <lispb/error_or.h>
#include <lispb/indices.h>
#include <lispb/s7_export_flags.h>
#include <lispb/semantic_range.h>
#include <lispb/type_id.h>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace lispb {
class TypeGraph;

struct S7Exports {
    auto find(TypeId type) const -> std::optional<std::uint32_t>;

    std::vector<StringId> constructor_paths;
    std::vector<ioj::IndexSpan> constructor_ranges;

    std::vector<TypeId> types;
    std::vector<S7ExportFlags> flags;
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
