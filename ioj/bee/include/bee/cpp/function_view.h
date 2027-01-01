#pragma once

#include <bee/cpp/function_definition.h>
#include <bee/cpp/function_flags.h>

#include <span>

namespace bee::cpp {

struct FunctionView {
    Syntax name{};
    CppTypeId return_type{};
    FunctionKind kind{FunctionKind::ordinary};
    std::span<FunctionParameterId const> parameters;
    FunctionImplementationView implementation{};
    FunctionExceptionKind exception_kind{};
    FunctionReceiver receiver{FunctionReceiver::unqualified};
    FunctionFlags flags{};
};

}
