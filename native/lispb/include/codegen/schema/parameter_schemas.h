#pragma once
#include <codegen/schema/indices.h>
#include <codegen/schema/schema_initializer.h>
#include <lispb/indexed_column.h>
#include <lispb/indices.h>

#include <optional>

namespace lispb::codegen {

struct ParameterSchemas {
    using Indexing = OneBasedIndex<ParameterId>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;

    [[nodiscard]] auto append() -> ParameterId;
    [[nodiscard]] auto index(ParameterId id) const -> std::uint32_t;
    void clear();

    Column<TypeRefId> type;
    Column<StringId> name;
    Column<std::optional<SchemaInitializer>> default_value;
    Column<bool> is_pack;
};

}
