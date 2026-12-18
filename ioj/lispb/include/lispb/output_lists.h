#pragma once
#include <ioj/index_span.h>

#include <vector>

namespace lispb::output_detail {
struct Lists {
    std::vector<ioj::IndexSpan> header;
    std::vector<ioj::IndexSpan> rows;
};
}
