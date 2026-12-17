#pragma once

#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/schema/declarations/declaration_handle.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/s7_projection.h>
#include <lispb/schema/declarations/schema_range.h>
#include <lispb/syntax/source_span.h>

#include <cstdint>
#include <optional>
#include <vector>

namespace lispb {

struct RecordGroup {
    StringId name;
    SchemaRange<StringId> members;
};

enum class ConstructorMode : std::uint8_t { inferred, all, listed };

struct ConstructorArgument {
    StringId name;
    SourceSpan span;
};
struct RecordConstructor {
    ConstructorMode mode{};
    std::vector<ConstructorArgument> arguments;
};

struct RecordSchemas {
    using Indexing = TaggedIndex<DeclarationHandle, LanguageKeyword::record>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;

    [[nodiscard]] auto append() -> DeclarationHandle;

    Column<std::optional<StringId>> constraint_policy;
    Column<std::uint8_t> generate_member_names;
    Column<RecordConstructor> constructor;
    Column<std::optional<S7Projection>> s7_projection;
    Column<std::optional<std::uint64_t>> invalid_value;
    Column<std::optional<lispb::LanguageKeyword>> bit_order;
    Column<std::uint8_t> packed;
    Column<std::optional<std::uint32_t>> bits;
    Column<StringId> name;
    Column<std::uint8_t> cpp_projection;
    Column<SchemaRange<ChildOccurrenceId>> members;
    Column<SchemaRange<RecordGroup>> groups;
    Column<StringId> export_specifier;
    Column<lispb::LanguageKeyword> comparison;
    Column<SchemaRange<FunctionSchemaId>> functions;
};

}
