#pragma once
#include <lispb/cpp/range.h>
#include <lispb/cpp/syntax.h>

#include <vector>
namespace lispb::cpp::ir {
struct TemplateIdExprs {
    std::vector<Syntax> callee;
    std::vector<Range> arguments;
};
}
