#pragma once

#include <ioj/index_span.h>

#include <lispb/cpp/template_id.h>

#include <vector>

namespace lispb::cpp::ir {

struct LambdaExprs {
    std::vector<ioj::IndexSpan> captures;
    std::vector<ioj::IndexSpan> parameters;
    std::vector<ioj::IndexSpan> body;
    std::vector<TemplateId> template_declaration;
};

} // namespace lispb::cpp::ir
