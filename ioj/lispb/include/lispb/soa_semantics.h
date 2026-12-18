#pragma once

#include <lispb/indexed_column.h>
#include <lispb/language_keyword.h>
#include <lispb/schema_indices.h>
#include <lispb/schema_range.h>
#include <lispb/semantic_indices.h>

namespace lispb {

struct SoaSemantics {
    using Indexing = TaggedIndex<TypeId, LanguageKeyword::table>;

    ListColumn<FunctionId, Indexing> functions;
    ListColumn<FunctionId, Indexing> mutable_view_functions;
    ListColumn<FunctionId, Indexing> const_view_functions;
};

}
