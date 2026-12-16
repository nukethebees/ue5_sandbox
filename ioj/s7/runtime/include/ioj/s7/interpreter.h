#pragma once

#include <ioj/s7/ast_limits.h>
#include <ioj/s7/ast_result.h>
#include <ioj/s7/interpreter_options.h>
#include <ioj/s7/sources.h>

#include <expected>
#include <memory>
#include <string>
#include <string_view>

namespace ioj::s7 {
using EvaluationResult = std::expected<std::string, std::string>;

// Own one isolated runtime. Returned text and AST data outlive this interpreter.
class Interpreter {
  public:
    Interpreter();
    explicit Interpreter(InterpreterOptions options);
    ~Interpreter();

    Interpreter(Interpreter const&) = delete;
    auto operator=(Interpreter const&) -> Interpreter& = delete;

    [[nodiscard]] auto evaluate(std::string_view expression) -> EvaluationResult;
    [[nodiscard]] auto evaluate_ast(std::string_view expression, AstLimits limits = {})
        -> AstResult;
    // Use the same source store for all imports on this interpreter.
    // Each root and its nested imports share a fresh file and byte budget.
    // A requested source snapshot is available even when evaluation of the captured file fails.
    [[nodiscard]] auto import_ast(S7Sources& sources,
                                  std::string_view directory,
                                  std::string_view path,
                                  char const* export_name,
                                  S7FileIndex* source = nullptr) -> AstResult;
    [[nodiscard]] auto import_source_ast(S7Sources& sources,
                                         std::string_view source,
                                         std::string_view label,
                                         char const* export_name,
                                         AstLimits limits = {}) -> AstResult;
  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
