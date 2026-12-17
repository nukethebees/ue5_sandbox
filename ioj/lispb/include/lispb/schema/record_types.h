#pragma once

#include <lispb/indexed_column.h>
#include <lispb/language_keyword.h>
#include <lispb/schema/indices.h>
#include <lispb/schema/record_fields.h>
#include <lispb/schema/semantic_range.h>

#include <cstdint>
#include <span>
#include <vector>

namespace lispb {

struct RecordTypes {
    using Index = TaggedIndex<TypeId, LanguageKeyword::record>;

    [[nodiscard]] auto members_of(TypeId id) const -> std::span<ResolvedChildId const>;
    void set_members(TypeId id, std::span<ResolvedChildId const> values);

    IndexedColumn<ReaderRequirements, Index> readers;
    IndexedColumn<RecordFields, Index> fields;
    IndexedColumn<std::vector<RecordArgument>, Index> arguments;
    IndexedColumn<SemanticRange, Index> members;
    std::vector<ResolvedChildId> members_values;
};

} // namespace lispb
