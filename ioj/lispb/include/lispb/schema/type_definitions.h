#pragma once

#include <lispb/indexed_column.h>
#include <lispb/language_keyword.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/enum_array_types.h>
#include <lispb/schema/indices.h>
#include <lispb/schema/record_types.h>
#include <lispb/schema/resolved_children.h>
#include <lispb/schema/soa_columns.h>
#include <lispb/schema/soa_types.h>
#include <lispb/schema/tagged_union_types.h>

namespace lispb {

struct TypeDefinitions {
    EnumArrayTypes enum_arrays;
    IndexedColumn<TypeRefId, TaggedIndex<TypeId, LanguageKeyword::integer_scalar>>
        scalar_relationships;
    ResolvedChildren children;
    RecordTypes records;
    TaggedUnionTypes tagged_unions;
    SoaTypes soas;
    SoaColumns soa_columns;
};

} // namespace lispb
