#pragma once

#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/schema/declarations/cpp_projection.h>
#include <lispb/schema/declarations/declaration_handle.h>
#include <lispb/schema/declarations/declaration_kind.h>
#include <lispb/schema/declarations/fixed_point_form.h>
#include <lispb/schema/declarations/fixed_point_rounding.h>

#include <cstdint>
#include <optional>

namespace lispb::codegen {

struct FixedPointSchemas {
    using Indexing = TaggedIndex<DeclarationHandle, DeclarationKind::fixed_point>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;

    [[nodiscard]] auto append() -> DeclarationHandle;
    [[nodiscard]] auto index(DeclarationHandle id) const -> std::uint32_t;
    void clear();

    Column<StringId> name;
    Column<std::optional<CppProjection>> cpp_projection;
    Column<FixedPointForm> form;
    Column<std::uint8_t> signedness;
    Column<std::uint32_t> total_bits;
    Column<std::uint32_t> fractional_bits;
    Column<FixedPointRounding> rounding;
    Column<std::optional<double>> minimum_value;
    Column<std::optional<double>> maximum_value;
};

}
