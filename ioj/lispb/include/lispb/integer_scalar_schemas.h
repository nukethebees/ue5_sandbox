#pragma once

#include <lispb/bit_width.h>
#include <lispb/declaration_indices.h>
#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/packed_integer_value.h>
#include <lispb/schema_indices.h>
#include <lispb/schema_range.h>

#include <cstdint>
#include <optional>
#include <vector>

namespace lispb {

struct IntegerScalarSchemas {
    using Indexing = TaggedIndex<TypeId, LanguageKeyword::integer_scalar>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;
    Column<std::uint8_t> signedness;
    Column<PackedIntegerValue> minimum_value;
    Column<PackedIntegerValue> maximum_value;
    Column<BitWidth> bit_width;
    ListColumn<PackedNamedCodeId, Indexing> named_codes;
    Column<std::vector<PackedIntegerValue>> sentinels;
    Column<std::uint8_t> covers_encoding;

    ListColumn<lispb::LanguageKeyword, Indexing> operators;
    Column<std::optional<SemanticRelationId>> relationship;
};

}
