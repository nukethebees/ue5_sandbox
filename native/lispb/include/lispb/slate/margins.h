#pragma once

#include <lispb/indices.h>
#include <lispb/slate/range.h>

#include <vector>
namespace lispb::slate {

struct Margins {
    std::vector<Range> values;
    std::vector<lispb::StringId> bindings;
};

}
