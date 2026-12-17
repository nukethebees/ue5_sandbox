#pragma once

#include <lispb/indexed_column.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/indices.h>

#include <cstdint>
#include <vector>

namespace lispb {

struct EnumArrayTypes {
    using Index = TaggedIndex<TypeId, LanguageKeyword::enum_array>;

    IndexedColumn<TypeRefId, Index> index_type;
    IndexedColumn<TypeRefId, Index> value_type;
    IndexedColumn<std::vector<StringId>, Index> field_names;
};

} // namespace lispb
