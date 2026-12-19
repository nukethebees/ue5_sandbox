#pragma once

#include <lispb/indexed_column.h>
#include <lispb/language_keyword.h>
#include <lispb/s7_projection.h>
#include <lispb/schema_indices.h>
#include <lispb/type_expressions.h>

#include <optional>

namespace lispb {

struct EnumArrays {
    using Indexing = TaggedIndex<TypeId, LanguageKeyword::enum_array>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;

    Column<std::optional<S7Projection>> s7_projection;
    TypeExpressions<Indexing> index_type;
    TypeExpressions<Indexing> value_type;
};

}
