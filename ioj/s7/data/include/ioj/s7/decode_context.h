#pragma once

#include <ioj/s7/ast.h>
#include <ioj/s7/ast_result.h>
#include <ioj/s7/read_mode.h>

#include <string_view>

namespace ioj::s7 {
struct DecodeContext {
    Ast const& ast;
    NodeIndex node;
    std::string_view path;
    ReadMode mode;
    AstDiagnostics& errors;
};
}
