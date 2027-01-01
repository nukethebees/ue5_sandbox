#pragma once
#include <ioj/index_span.h>
#include <ioj/virtual_array.h>

#include <bee/cpp/syntax.h>
namespace bee::cpp::ir {
struct TemplateIdExprs {
    ioj::VirtualArray<Syntax> callee;
    ioj::VirtualArray<ioj::IndexSpan> arguments;
};
}
