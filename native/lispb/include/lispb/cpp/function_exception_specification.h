#pragma once

#include <lispb/cpp/expr.h>
#include <lispb/cpp/function_exception_kind.h>

namespace lispb::codegen {

struct FunctionExceptionSpecification {
    FunctionExceptionKind kind{FunctionExceptionKind::potentially_throwing};
    Expr condition{};
};

}
