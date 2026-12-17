#pragma once

#include <lispb/indexed_column.h>
#include <lispb/language_keyword.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/indices.h>
#include <lispb/schema/semantic_range.h>

#include <cstdint>
#include <span>
#include <vector>

namespace lispb {

struct ResolvedCase {
    ResolvedChildId child;
    EnumeratorId enumerator;
    std::uint64_t code;
};

struct TaggedUnionTypes {
    using Index = TaggedIndex<TypeId, LanguageKeyword::tagged_union>;

    void set_cases(TypeId id, std::span<ResolvedCase const> values);
    [[nodiscard]] auto cases_of(TypeId id) const -> std::span<ResolvedCase const>;

    IndexedColumn<ResolvedChildId, Index> tag;
    IndexedColumn<SemanticRange, Index> cases;
    std::vector<ResolvedCase> case_values;
};

}
