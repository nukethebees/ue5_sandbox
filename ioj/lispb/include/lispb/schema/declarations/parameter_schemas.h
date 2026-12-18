#pragma once
#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/schema_initializer.h>
#include <lispb/schema/type_expressions.h>

#include <optional>

namespace lispb {

struct ParameterSchemas {
    using Indexing = OneBasedIndex<ParameterId>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;

    [[nodiscard]] auto append() -> ParameterId;

    TypeExpressions<Indexing> type;
    Column<StringId> name;
    Column<std::optional<SchemaInitializer>> default_value;
    Column<bool> is_pack;
};

}
