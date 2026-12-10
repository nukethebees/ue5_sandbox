#pragma once

#include <lispb/cpp/block_id.h>
#include <lispb/cpp/ir/range.h>

#include <vector>

namespace lispb::cpp::ir {

struct FunctionBodies {
    std::vector<BlockId> block;
    std::vector<Range> initializers;
};

}
