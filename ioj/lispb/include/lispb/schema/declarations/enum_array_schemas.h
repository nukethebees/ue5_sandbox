#pragma once

#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/schema/declarations/cpp_projection.h>
#include <lispb/schema/declarations/declaration_handle.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/s7_projection.h>

#include <cstdint>
#include <optional>

namespace lispb {

struct EnumArraySchemas {
    using Indexing = TaggedIndex<DeclarationHandle, LanguageKeyword::enum_array>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;

    [[nodiscard]] auto append() -> DeclarationHandle;
    [[nodiscard]] auto index(DeclarationHandle id) const -> std::uint32_t;
    void clear();

    Column<StringId> name;
    Column<std::optional<CppProjection>> cpp_projection;
    Column<std::optional<S7Projection>> s7_projection;
    Column<TypeRefId> index_type;
    Column<TypeRefId> value_type;
};

}
