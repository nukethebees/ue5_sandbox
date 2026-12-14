#pragma once

#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/schema_range.h>

#include <cstdint>
#include <optional>

namespace lispb {

struct FacadeMethodSchemas {
    using Indexing = OneBasedIndex<FacadeMethodId>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;

    [[nodiscard]] auto append() -> FacadeMethodId;
    [[nodiscard]] auto index(FacadeMethodId id) const -> std::uint32_t;
    void clear();

    Column<StringId> name;
    Column<TypeRefId> return_type;
    Column<SchemaRange<ParameterId>> parameters;
    Column<std::uint8_t> is_const;
    Column<std::uint8_t> is_noexcept;
    Column<std::optional<StringId>> target_name;
    Column<std::optional<lispb::LanguageKeyword>> access;
};

}
