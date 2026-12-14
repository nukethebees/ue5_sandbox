#pragma once

#include <lispb/indices.h>
#include <lispb/slate/child_id.h>
#include <lispb/slate/range.h>
#include <lispb/syntax/source_span.h>

#include <vector>
namespace lispb::slate {

struct Widgets {
    std::vector<lispb::StringId> types;
    std::vector<Range> arguments;
    std::vector<ChildId> contents;
    std::vector<lispb::SourceSpan> spans;
};

}
