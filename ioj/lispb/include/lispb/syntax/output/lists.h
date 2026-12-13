#pragma once
#include <lispb/syntax/output/range.h>

#include <vector>

namespace lispb::output_detail {
struct Lists {
    std::vector<Range> header;
    std::vector<Range> rows;
};
}
