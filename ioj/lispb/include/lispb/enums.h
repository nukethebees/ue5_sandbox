#pragma once

#include <lispb/declaration_indices.h>
#include <lispb/enum_tables.h>
#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/schema_indices.h>
#include <lispb/schema_range.h>
#include <lispb/signed_magnitude.h>

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace lispb {

struct Enums {
    using Indexing = TaggedIndex<TypeId, LanguageKeyword::enum_>;
    using EnumeratorIndexing = OneBasedIndex<EnumeratorId>;
    template <typename T>
    using EnumeratorColumn = IndexedColumn<T, EnumeratorIndexing>;

    [[nodiscard]] auto append_enumerator() -> EnumeratorId;

    auto non_count_values(TypeId id) const -> std::span<EnumeratorId const> {
        auto const all{values[id]};
        auto const row{Indexing::offset(id)};
        return metadata.count_value()[row].value ? all.first(all.size() - 1) : all;
    }

    EnumMetadata metadata;
    EnumGroups groups;

    ListColumn<EnumeratorId, Indexing> values;
    ListColumn<LanguageKeyword, Indexing> helpers;

    EnumeratorColumn<StringId> enumerator_name;
    EnumeratorColumn<SignedMagnitude> enumerator_code;
    EnumeratorColumn<std::optional<StringId>> enumerator_display_name;
    EnumeratorColumn<std::optional<StringId>> enumerator_serialized_name;
    EnumeratorColumn<std::uint8_t> enumerator_sentinel;
    ListColumn<StringId, EnumeratorIndexing> enumerator_groups;

    std::vector<EnumeratorId> group_ordered_values;
    std::vector<EnumeratorId> group_distinct_values;
};

}
