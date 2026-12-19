#pragma once
#include <ioj/index_span.h>

#include <lispb/cpp/function_body_layout.h>
#include <lispb/cpp/function_exception_kind.h>
#include <lispb/cpp/function_flags.h>
#include <lispb/cpp/function_implementation_id.h>
#include <lispb/cpp/function_kind.h>
#include <lispb/cpp/function_receiver.h>
#include <lispb/cpp/indices.h>
#include <lispb/cpp/return_syntax.h>
#include <lispb/cpp/syntax.h>
#include <lispb/cpp/template_id.h>
#include <lispb/indices.h>

#include <vector>

namespace lispb::cpp::ir {

struct Functions {
    std::vector<Syntax> name;
    std::vector<CppTypeId> return_type;
    std::vector<ReturnSyntax> return_syntax;
    std::vector<FunctionKind> kind;
    std::vector<ioj::IndexSpan> parameters;
    std::vector<FunctionImplementationId> implementation;
    std::vector<FunctionExceptionKind> exception_kind;
    std::vector<FunctionReceiver> receiver;
    std::vector<FunctionFlags> flags;
    std::vector<TemplateId> template_declaration;
    std::vector<Expr> requires_clause;
    std::vector<FunctionBodyLayout> body_layout;
};

} // namespace lispb::cpp::ir
