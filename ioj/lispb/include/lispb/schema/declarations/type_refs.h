#pragma once

#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/indices.h>

#include <cstdint>

namespace lispb {

struct TypeRefs {
    using Indexing = OneBasedIndex<TypeRefId>;
    template <typename T>
    using Column = IndexedColumn<T, Indexing>;

    [[nodiscard]] auto append() -> TypeRefId;
    auto plain(TypeRefId id) const -> bool {
        return form[id] == LanguageKeyword::value && !is_const[id];
    }

    Column<TypeId> target;
    Column<LanguageKeyword> form;
    Column<std::uint8_t> is_const;
};

}
