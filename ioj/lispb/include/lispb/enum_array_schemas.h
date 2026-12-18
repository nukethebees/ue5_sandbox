#pragma once

#include <lispb/declaration_indices.h>
#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/s7_projection.h>
#include <lispb/schema_indices.h>
#include <lispb/type_expressions.h>

#include <cstdint>
#include <optional>
#include <vector>

namespace lispb {

struct EnumArraySchemas {
    using Indexing = TaggedIndex<TypeId, LanguageKeyword::enum_array>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;

    Column<std::optional<S7Projection>> s7_projection;
    Column<std::vector<StringId>> field_names;
    TypeExpressions<Indexing> index_type;
    TypeExpressions<Indexing> value_type;
};

}
