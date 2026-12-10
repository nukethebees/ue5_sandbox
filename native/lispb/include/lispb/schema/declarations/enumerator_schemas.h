#pragma once

#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/schema_range.h>
#include <lispb/signed_magnitude.h>

#include <cstdint>
#include <optional>

namespace lispb::codegen {

struct EnumeratorSchemas {
    using Indexing = OneBasedIndex<EnumeratorId>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;

    [[nodiscard]] auto append() -> EnumeratorId;
    [[nodiscard]] auto index(EnumeratorId id) const -> std::uint32_t;
    void clear();

    Column<StringId> name;
    Column<std::optional<SignedMagnitude>> initializer;
    Column<std::optional<StringId>> display_name;
    Column<std::optional<StringId>> serialized_name;
    Column<std::uint8_t> sentinel;
    Column<SchemaRange<StringId>> groups;
};

}
