#pragma once

#include <lispb/indices.h>
#include <lispb/syntax/source_span.h>

#include <vector>
namespace lispb::slate {

struct ExistingWidgets {
    std::vector<lispb::StringId> parameters;
    std::vector<lispb::SourceSpan> spans;
};

}
