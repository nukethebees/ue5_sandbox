#pragma once

#include <lispb/schema/child_occurrences.h>
#include <lispb/schema/enum_array_types.h>
#include <lispb/schema/enum_types.h>
#include <lispb/schema/external_types.h>
#include <lispb/schema/facade_types.h>
#include <lispb/schema/integer_scalar_types.h>
#include <lispb/schema/record_types.h>
#include <lispb/schema/soa_columns.h>
#include <lispb/schema/soa_types.h>
#include <lispb/schema/tagged_union_types.h>

namespace lispb::schema {

struct TypeDefinitions {
    ExternalTypes externals;
    EnumTypes enums;
    EnumArrayTypes enum_arrays;
    IntegerScalarTypes integer_scalars;
    ChildOccurrences children;
    RecordTypes records;
    TaggedUnionTypes tagged_unions;
    SoaTypes soas;
    FacadeTypes facades;
    SoaColumns soa_columns;
};

} // namespace lispb::schema
