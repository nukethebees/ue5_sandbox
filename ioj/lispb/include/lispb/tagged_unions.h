#pragma once

#include <ioj/index_span.h>

#include <lispb/type_id.h>

#include <cassert>
#include <optional>
#include <span>
#include <vector>

namespace lispb {

struct TaggedUnions {
    auto cases(TypeId id) const -> std::span<std::optional<TypeId> const> {
        assert(id.kind() == TypeKind::TaggedUnion);
        auto const range{case_ranges[id.tagged_union().value()]};
        return std::span{case_types}.subspan(range.offset, range.count);
    }

    std::vector<TypeId> tags;
    std::vector<ioj::IndexSpan> case_ranges;
    std::vector<std::optional<TypeId>> case_types;
};

}
