#pragma once

#include <bee/cpp/function_exception_kind.h>
#include <bee/cpp/function_flags.h>
#include <bee/cpp/function_implementation.h>
#include <bee/cpp/function_kind.h>
#include <bee/cpp/function_receiver.h>
#include <bee/cpp/indices.h>
#include <bee/cpp/syntax.h>
#include <bee/indices.h>

#include <vector>

namespace bee::cpp {

// Assemble locally, then publish an immutable function with CppIR::add_function().
struct FunctionDefinition {
    static constexpr FunctionFlags constexpr_function{true, false};
    static constexpr FunctionFlags nodiscard_constexpr{true, true};

    Syntax name{};
    CppTypeId return_type{};
    FunctionKind kind{FunctionKind::ordinary};
    std::vector<FunctionParameterId> parameters;
    FunctionImplementation implementation{};
    FunctionExceptionKind exception_kind{};
    FunctionReceiver receiver{FunctionReceiver::unqualified};
    FunctionFlags flags{};
};

}
