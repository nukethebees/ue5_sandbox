#pragma once

#include <lispb/indices.h>
#include <lispb/slate/range.h>
#include <lispb/syntax/source_span.h>

#include <vector>
namespace lispb::slate {

struct CalledWidgets {
    std::vector<lispb::StringId> parameters;
    std::vector<Range> arguments;
    std::vector<lispb::SourceSpan> spans;
};

}
