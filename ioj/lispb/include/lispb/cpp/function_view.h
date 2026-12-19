#pragma once

#include <lispb/cpp/function_definition.h>
#include <lispb/cpp/function_flags.h>

#include <span>

namespace lispb::cpp {

struct FunctionView {
    Syntax name{};
    CppTypeId return_type{};
    ReturnSyntax return_syntax{ReturnSyntax::direct};
    FunctionKind kind{FunctionKind::ordinary};
    std::span<FunctionParameterId const> parameters;
    FunctionImplementationView implementation{};
    FunctionExceptionKind exception_kind{};
    FunctionReceiver receiver{FunctionReceiver::unqualified};
    FunctionFlags flags{};
    TemplateId template_declaration{};
    Expr requires_clause{};
    FunctionBodyLayout body_layout{FunctionBodyLayout::expanded};
};

}
