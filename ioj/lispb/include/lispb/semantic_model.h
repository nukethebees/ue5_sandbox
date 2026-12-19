#pragma once

#include <lispb/child_occurrences.h>
#include <lispb/declaration_indices.h>
#include <lispb/enumerators.h>
#include <lispb/functions.h>
#include <lispb/language_keyword.h>
#include <lispb/packed_named_codes.h>
#include <lispb/parameters.h>
#include <lispb/schema_indices.h>
#include <lispb/schema_initializer.h>
#include <lispb/soa_columns.h>
#include <lispb/soa_mask_dimensions.h>

namespace lispb {

class SemanticModel {
  public:
    InitializerValues initializers;
    ChildOccurrences children;
    Enumerators enumerators;
    Functions functions;
    PackedNamedCodes packed_named_codes;
    Parameters parameters;

    SoaMaskDimensions soa_mask_dimensions;
    SoaColumns soa_columns;

    auto nested(SoaColumnId member) const -> TypeId {
        auto const ref{soa_columns.type[member]};
        auto const id{ref.type};
        return id.kind() == LanguageKeyword::table && ref.plain() ? id : TypeId{};
    }
};

}
