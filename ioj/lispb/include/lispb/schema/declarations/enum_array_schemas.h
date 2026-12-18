#pragma once

#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/s7_projection.h>
#include <lispb/schema/indices.h>
#include <lispb/schema/type_expressions.h>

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
