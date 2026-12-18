#pragma once
#include <lispb/declaration_indices.h>
#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/schema_initializer.h>
#include <lispb/type_expressions.h>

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
