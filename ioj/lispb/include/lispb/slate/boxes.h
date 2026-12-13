#pragma once

#include <lispb/slate/box_orientation.h>
#include <lispb/slate/range.h>
#include <lispb/syntax/source_span.h>

#include <vector>
namespace lispb::slate {

struct Boxes {
    std::vector<BoxOrientation> orientations;
    std::vector<Range> slots;
    std::vector<lispb::SourceSpan> spans;
};

}
