#pragma once

#include <lispb/cpp/function_body_layout.h>
#include <lispb/cpp/function_exception_kind.h>
#include <lispb/cpp/function_flags.h>
#include <lispb/cpp/function_implementation.h>
#include <lispb/cpp/function_kind.h>
#include <lispb/cpp/function_receiver.h>
#include <lispb/cpp/indices.h>
#include <lispb/cpp/return_syntax.h>
#include <lispb/cpp/syntax.h>
#include <lispb/cpp/template_id.h>
#include <lispb/indices.h>

#include <vector>

namespace lispb::cpp {

// Assemble locally, then publish an immutable function with CppIR::add_function().
struct FunctionDefinition {
    static constexpr FunctionFlags constexpr_function{true, false};
    static constexpr FunctionFlags nodiscard_constexpr{true, true};

    Syntax name{};
    CppTypeId return_type{};
    ReturnSyntax return_syntax{ReturnSyntax::direct};
    FunctionKind kind{FunctionKind::ordinary};
    std::vector<FunctionParameterId> parameters;
    // Leave empty for a declaration without an implementation.
    FunctionImplementation implementation{};
    FunctionExceptionKind exception_kind{};
    FunctionReceiver receiver{FunctionReceiver::unqualified};
    FunctionFlags flags{};
    TemplateId template_declaration{};
    Expr requires_clause{};
    FunctionBodyLayout body_layout{FunctionBodyLayout::expanded};
};

}
