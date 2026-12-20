#pragma once

#include <ioj/index_span.h>

#include <lispb/language_keyword.h>
#include <lispb/semantic_indices.h>

#include <cassert>
#include <span>
#include <vector>

namespace lispb {

struct TaggedUnions {
    auto cases(TypeId id) const -> std::span<TypeId const> {
        assert(id.kind() == LanguageKeyword::TaggedUnion);
        auto const range{case_ranges[id.index()]};
        return std::span{case_types}.subspan(range.offset, range.count);
    }

    std::vector<TypeId> tags;
    std::vector<ioj::IndexSpan> case_ranges;
    std::vector<TypeId> case_types;
};

}
