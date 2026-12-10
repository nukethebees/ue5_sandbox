#pragma once

#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/schema/declarations/cpp_projection.h>
#include <lispb/schema/declarations/declaration_handle.h>
#include <lispb/schema/declarations/declaration_kind.h>
#include <lispb/schema/declarations/enum_ordering.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/native_enum_helper.h>
#include <lispb/schema/declarations/schema_range.h>
#include <lispb/schema/enum_signedness.h>

#include <cstdint>
#include <optional>

namespace lispb::codegen {

struct EnumSchemas {
    using Indexing = TaggedIndex<DeclarationHandle, DeclarationKind::enumeration>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;

    [[nodiscard]] auto append() -> DeclarationHandle;
    [[nodiscard]] auto index(DeclarationHandle id) const -> std::uint32_t;
    void clear();

    Column<StringId> name;
    Column<std::optional<StringId>> description;
    Column<std::optional<CppProjection>> cpp_projection;
    Column<std::optional<TypeRefId>> underlying_type;
    Column<SchemaRange<EnumeratorId>> values;
    Column<SchemaRange<EnumeratorId>> declared_values;
    Column<EnumOrdering> ordering;
    Column<SchemaRange<StringId>> group_order;
    Column<SchemaRange<StringId>> contiguous_groups;
    Column<std::optional<StringId>> count;
    Column<std::optional<std::uint8_t>> bit_width;
    Column<schema::EnumSignedness> signedness;
    Column<std::uint8_t> enum_array;
    Column<std::uint8_t> native_api;
    Column<SchemaRange<NativeEnumHelper>> helpers;
};

}
