#pragma once

#include <ioj/index_span.h>
#include <ioj/virtual_array.h>

#include <lispb/type_id.h>

#include <cassert>
#include <optional>
#include <span>

namespace lispb {

struct TaggedUnions {
    auto cases(TypeId id) const -> std::span<std::optional<TypeId> const> {
        assert(id.kind() == TypeKind::TaggedUnion);
        auto const range{case_ranges[id.tagged_union().value()]};
        return std::span{case_types}.subspan(range.offset, range.count);
    }

    ioj::VirtualArray<TypeId> tags;
    ioj::VirtualArray<ioj::IndexSpan> case_ranges;
    ioj::VirtualArray<std::optional<TypeId>> case_types;
};

}
