#pragma once

#include <lispb/declaration_indices.h>
#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/record_fields.h>
#include <lispb/s7_projection.h>
#include <lispb/schema_indices.h>
#include <lispb/schema_range.h>
#include <lispb/syntax/source_span.h>

#include <cstdint>
#include <optional>
#include <vector>

namespace lispb {

struct RecordGroup {
    StringId name;
    std::vector<RecordFieldPath> members;
};

struct RecordSchemas {
    using Indexing = TaggedIndex<TypeId, LanguageKeyword::record>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;

    Column<std::optional<StringId>> constraint_policy;
    Column<std::uint8_t> generate_member_names;
    Column<ReaderRequirements> readers;
    Column<RecordFields> fields;
    Column<std::vector<RecordArgument>> arguments;
    Column<std::optional<S7Projection>> s7_projection;
    Column<std::optional<std::uint64_t>> invalid_value;
    Column<std::optional<lispb::LanguageKeyword>> bit_order;
    Column<std::uint8_t> packed;
    Column<std::optional<std::uint32_t>> bits;
    ListColumn<ResolvedChildId, Indexing> members;
    Column<std::vector<RecordGroup>> groups;
    Column<StringId> export_specifier;
    Column<lispb::LanguageKeyword> comparison;
    ListColumn<FunctionSchemaId, Indexing> functions;
};

}
