#pragma once

#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/schema/bit_width.h>
#include <lispb/schema/declarations/declaration_handle.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/packed_integer_value.h>
#include <lispb/schema/declarations/schema_range.h>

#include <cstdint>
#include <optional>
#include <vector>

namespace lispb {

struct IntegerDomains {
    template <typename T>
    using Column = IndexedColumn<T, OneBasedIndex<IntegerDomainId>>;
    Column<std::uint8_t> signedness;
    Column<PackedIntegerValue> minimum_value;
    Column<PackedIntegerValue> maximum_value;
    Column<BitWidth> bit_width;
    Column<SchemaRange<PackedNamedCodeId>> named_codes;
    Column<std::vector<PackedIntegerValue>> sentinels;
    Column<std::uint8_t> covers_encoding;
};

struct IntegerScalarSchemas {
    using Indexing = TaggedIndex<DeclarationHandle, LanguageKeyword::integer_scalar>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;

    [[nodiscard]] auto append() -> DeclarationHandle;

    Column<StringId> name;
    Column<std::uint8_t> cpp_projection;
    Column<IntegerDomainId> domain;
    Column<SchemaRange<lispb::LanguageKeyword>> operators;
    Column<std::optional<SemanticRelationId>> relationship;
};

}
