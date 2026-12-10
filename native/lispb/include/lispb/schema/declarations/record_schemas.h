#pragma once

#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/schema/declarations/cpp_projection.h>
#include <lispb/schema/declarations/declaration_handle.h>
#include <lispb/schema/declarations/declaration_kind.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/layout_kind.h>
#include <lispb/schema/declarations/packed_bit_order.h>
#include <lispb/schema/declarations/packed_byte_order.h>
#include <lispb/schema/declarations/record_comparison.h>
#include <lispb/schema/declarations/schema_range.h>

#include <cstdint>
#include <optional>

namespace lispb::codegen {

struct RecordGroup {
    StringId name;
    SchemaRange<StringId> members;
};

struct RecordSchemas {
    using Indexing = TaggedIndex<DeclarationHandle, DeclarationKind::record>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;

    [[nodiscard]] auto append() -> DeclarationHandle;
    [[nodiscard]] auto index(DeclarationHandle id) const -> std::uint32_t;
    void clear();

    Column<std::optional<StringId>> constraint_policy;
    Column<std::uint8_t> generate_member_names;
    Column<std::uint8_t> generate_s7_writer;
    Column<SchemaRange<StringId>> s7_writer_includes;
    Column<std::optional<StringId>> s7_tag;
    Column<std::uint8_t> s7_positional;
    Column<std::uint8_t> s7_constructor;
    Column<SchemaRange<StringId>> s7_reader_includes;
    Column<std::optional<std::uint64_t>> invalid_value;
    Column<std::optional<PackedBitOrder>> bit_order;
    Column<std::optional<PackedByteOrder>> byte_order;
    Column<LayoutKind> layout;
    Column<std::optional<std::uint32_t>> bits;
    Column<StringId> name;
    Column<std::optional<CppProjection>> cpp_projection;
    Column<SchemaRange<ChildOccurrenceId>> members;
    Column<SchemaRange<RecordGroup>> groups;
    Column<StringId> export_specifier;
    Column<RecordComparison> comparison;
    Column<std::uint8_t> comparison_noexcept;
    Column<SchemaRange<FunctionSchemaId>> functions;
};

}
