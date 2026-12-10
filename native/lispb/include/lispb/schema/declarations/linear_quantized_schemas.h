#pragma once

#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/schema/declarations/cpp_projection.h>
#include <lispb/schema/declarations/declaration_handle.h>
#include <lispb/schema/declarations/declaration_kind.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/quantization_clipping.h>

#include <cstdint>
#include <optional>

namespace lispb::codegen {

struct LinearQuantizedSchemas {
    using Indexing = TaggedIndex<DeclarationHandle, DeclarationKind::linear_quantized>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;

    [[nodiscard]] auto append() -> DeclarationHandle;
    [[nodiscard]] auto index(DeclarationHandle id) const -> std::uint32_t;
    void clear();

    Column<StringId> name;
    Column<std::optional<CppProjection>> cpp_projection;
    Column<TypeRefId> source;
    Column<std::uint32_t> bit_width;
    Column<std::uint64_t> reserved_codes;
    Column<QuantizationClipping> clipping;
};

}
