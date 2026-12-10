#pragma once

#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/syntax/reference_name.h>

#include <optional>
#include <unordered_map>

namespace lispb {

struct TypeRefs {
    using Indexing = OneBasedIndex<TypeRefId>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;

    [[nodiscard]] auto append() -> TypeRefId;
    [[nodiscard]] auto index(TypeRefId id) const -> std::uint32_t;
    auto logical(TypeRefId id) const -> ReferenceName const*;
    auto unprefixed(TypeRefId id) const -> StringId;
    void clear();

    std::unordered_map<TypeRefId, ReferenceName> logical_names;
    Column<StringId> name;
    Column<StringId> suffix;
    Column<std::optional<StringId>> nested;
};

}
