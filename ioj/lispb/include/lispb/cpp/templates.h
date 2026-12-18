#pragma once
#include <ioj/index_span.h>

#include <lispb/indices.h>

#include <vector>
namespace lispb::cpp::ir {
struct Templates {
    std::vector<ioj::IndexSpan> parameters;
    std::vector<StringId> authored_text;
};
}
