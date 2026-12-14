#pragma once

#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/schema/declarations/cpp_projection.h>
#include <lispb/schema/declarations/declaration_handle.h>
#include <lispb/schema/declarations/declaration_kind.h>

#include <cstdint>
#include <optional>

namespace lispb {

struct FixedPointSchemas {
    using Indexing = TaggedIndex<DeclarationHandle, DeclarationKind::fixed_point>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;

    [[nodiscard]] auto append() -> DeclarationHandle;
    [[nodiscard]] auto index(DeclarationHandle id) const -> std::uint32_t;
    void clear();

    Column<StringId> name;
    Column<std::optional<CppProjection>> cpp_projection;
    Column<lispb::LanguageKeyword> form;
    Column<std::uint8_t> signedness;
    Column<std::uint32_t> total_bits;
    Column<std::uint32_t> fractional_bits;
    Column<lispb::LanguageKeyword> rounding;
    Column<std::optional<double>> minimum_value;
    Column<std::optional<double>> maximum_value;
};

}
