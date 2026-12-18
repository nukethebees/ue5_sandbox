#pragma once

#include <lispb/indexed_column.h>
#include <lispb/language_keyword.h>
#include <lispb/schema_indices.h>
#include <lispb/schema_range.h>
#include <lispb/semantic_indices.h>

namespace lispb {

struct RecordSemantics {
    using Indexing = TaggedIndex<TypeId, LanguageKeyword::record>;

    ListColumn<FunctionId, Indexing> functions;
};

}
