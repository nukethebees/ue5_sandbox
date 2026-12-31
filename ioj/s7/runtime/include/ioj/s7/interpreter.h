#pragma once

#include <ioj/s7/ast.h>
#include <ioj/s7/ast_limits.h>
#include <ioj/s7/interpreter_options.h>
#include <ioj/s7/sources.h>

#include <memory>
#include <string>
#include <string_view>

namespace ioj::s7 {

// Own one isolated runtime. Returned text and AST data outlive this interpreter.
class Interpreter {
  public:
    Interpreter();
    explicit Interpreter(InterpreterOptions options);
    ~Interpreter();

    Interpreter(Interpreter const&) = delete;
    auto operator=(Interpreter const&) -> Interpreter& = delete;

    [[nodiscard]] auto evaluate(std::string_view expression) -> std::string;
    [[nodiscard]] auto evaluate_ast(std::string_view expression, AstLimits limits = {}) -> Ast;
    // Use the same source store for all imports on this interpreter.
    [[nodiscard]] auto import_ast(S7Sources& sources,
                                  std::string_view directory,
                                  std::string_view path,
                                  char const* export_name,
                                  S7FileIndex* source = nullptr) -> Ast;
    [[nodiscard]] auto import_source_ast(S7Sources& sources,
                                         std::string_view source,
                                         char const* export_name,
                                         AstLimits limits = {}) -> Ast;
  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
