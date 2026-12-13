#pragma once

#include <lispb/indices.h>
#include <lispb/slate/value_id.h>
#include <lispb/syntax/source_span.h>

#include <vector>
namespace lispb::slate {

struct Bindings {
    std::vector<lispb::StringId> names;
    std::vector<ValueId> initializers;
    std::vector<lispb::SourceSpan> spans;
};

}
