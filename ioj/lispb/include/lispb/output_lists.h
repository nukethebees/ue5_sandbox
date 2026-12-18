#pragma once
#include <lispb/output_range.h>

#include <vector>

namespace lispb::output_detail {
struct Lists {
    std::vector<Range> header;
    std::vector<Range> rows;
};
}
