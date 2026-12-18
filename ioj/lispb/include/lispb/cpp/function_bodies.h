#pragma once

#include <ioj/index_span.h>

#include <lispb/cpp/block_id.h>

#include <vector>

namespace lispb::cpp::ir {

struct FunctionBodies {
    std::vector<BlockId> block;
    std::vector<ioj::IndexSpan> initializers;
};

}
