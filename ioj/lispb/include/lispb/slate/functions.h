#pragma once

#include <lispb/indices.h>
#include <lispb/slate/child_id.h>
#include <lispb/slate/range.h>

#include <vector>
namespace lispb::slate {

struct Functions {
    std::vector<lispb::StringId> names;
    std::vector<Range> parameters;
    std::vector<Range> bindings;
    std::vector<ChildId> roots;
};

}
