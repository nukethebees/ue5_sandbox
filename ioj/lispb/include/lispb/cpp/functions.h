#pragma once
#include <ioj/index_span.h>

#include <lispb/cpp/function_exception_id.h>
#include <lispb/cpp/function_flags.h>
#include <lispb/cpp/function_formatting.h>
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
    std::vector<FunctionExceptionId> exception_specification;
    std::vector<FunctionReceiver> receiver;
    std::vector<FunctionFlags> flags;
    std::vector<StringId> export_specifier;
    std::vector<TemplateId> template_declaration;
    std::vector<Expr> requires_clause;
    std::vector<FunctionFormatting> formatting;
    std::vector<ioj::IndexSpan> dependencies;
};

} // namespace lispb::cpp::ir
