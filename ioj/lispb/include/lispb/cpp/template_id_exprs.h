#pragma once
#include <ioj/index_span.h>
#include <ioj/virtual_array.h>

#include <lispb/cpp/syntax.h>
namespace lispb::cpp::ir {
struct TemplateIdExprs {
    ioj::VirtualArray<Syntax> callee;
    ioj::VirtualArray<ioj::IndexSpan> arguments;
};
}
