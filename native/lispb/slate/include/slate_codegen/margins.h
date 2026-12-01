#pragma once

#include <lispb/indices.h>
#include <slate_codegen/range.h>

#include <vector>
namespace slate_codegen::detail {

struct Margins {
    std::vector<Range> values;
    std::vector<lispb::StringId> bindings;
};

}
