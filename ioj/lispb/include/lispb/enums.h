#pragma once

#include <lispb/declaration_indices.h>
#include <lispb/enum_tables.h>
#include <lispb/indexed_column.h>
#include <lispb/language_keyword.h>
#include <lispb/schema_indices.h>
#include <lispb/schema_range.h>

#include <span>
#include <vector>

namespace lispb {

struct Enums {
    using Indexing = TaggedIndex<TypeId, LanguageKeyword::enum_>;

    auto non_count_values(TypeId id) const -> std::span<EnumeratorId const> {
        auto const all{values[id]};
        auto const row{Indexing::offset(id)};
        return metadata.count_value()[row].value ? all.first(all.size() - 1) : all;
    }

    EnumMetadata metadata;
    EnumGroups groups;

    ListColumn<EnumeratorId, Indexing> values;
    ListColumn<LanguageKeyword, Indexing> helpers;

    std::vector<EnumeratorId> group_ordered_values;
    std::vector<EnumeratorId> group_distinct_values;
};

}
