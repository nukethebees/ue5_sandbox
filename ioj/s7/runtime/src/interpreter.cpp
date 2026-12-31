#include <ioj/s7/interpreter.h>

#include "ast_materialization.h"
#include "gc_protection.h"
#include "sandbox_policy.h"
#include "script_bindings.h"
#include "value_operations.h"
#include <ioj/require.h>

#include <cstdlib>
#include <memory>
#include <new>
#include <string>
#include <utility>

namespace ioj::s7 {
namespace detail {
auto make_scheme() -> s7_scheme* {
    auto* const scheme{s7_init()};
    require(scheme != nullptr, "S7 initialization failed");
    return scheme;
}
auto evaluation_failed(s7_scheme*, s7_pointer) -> s7_pointer {
    require(false, "S7 evaluation failed");
    std::unreachable();
}

auto prepare_evaluation_body(s7_scheme* const scheme) -> s7_pointer {
    s7_define_variable(scheme, source_variable_name, s7_make_string(scheme, ""));
    return s7_eval_c_string(scheme, R"(
        (let ((host-catch catch))
          (lambda (on-error)
            (host-catch #t (lambda () (eval-string *sandbox-s7-source* (rootlet))) on-error))))");
}

auto object_to_string(s7_scheme* const scheme, s7_pointer const value) -> std::string {
    std::unique_ptr<char, decltype(&std::free)> const text{s7_object_to_c_string(scheme, value),
                                                           &std::free};
    require(text != nullptr, "S7 string conversion failed");
    return std::string{text.get()};
}
}

struct Interpreter::Impl {
    explicit Impl(InterpreterOptions options);
    auto evaluate_value(std::string_view expression) -> s7_pointer;
    auto ast(s7_pointer value, AstLimits limits) -> Ast;

    std::unique_ptr<s7_scheme, void (*)(s7_scheme*)> scheme_;
    detail::ScriptBindings bindings_;
    s7_pointer source_symbol_{};
    detail::GcProtection evaluation_body_;
    detail::GcProtection error_handler_;
    detail::GcProtection runtime_hooks_;
};

Interpreter::Interpreter()
    : Interpreter{InterpreterOptions{}} {}
Interpreter::Interpreter(InterpreterOptions options)
    : impl_{new (std::nothrow) Impl{options}} {
    require(impl_ != nullptr, "S7 interpreter allocation failed");
}

Interpreter::Impl::Impl(InterpreterOptions options)
    : scheme_{detail::make_scheme(), &s7_free}
    , bindings_{scheme_.get(), options}
    , source_symbol_{s7_make_symbol(scheme_.get(), detail::source_variable_name)}
    , evaluation_body_{scheme_.get(), detail::prepare_evaluation_body(scheme_.get())}
    , error_handler_{scheme_.get(),
                     s7_make_function(scheme_.get(),
                                      "#<evaluation-failed>",
                                      detail::evaluation_failed,
                                      2,
                                      0,
                                      false,
                                      nullptr)}
    // Preserve hooks referenced internally by s7 after their public bindings are revoked.
    , runtime_hooks_{
          scheme_.get(),
          s7_eval_c_string(
              scheme_.get(),
              "(list *unbound-variable-hook* *missing-close-paren-hook* *error-hook* "
              "*load-hook* *autoload-hook* *read-error-hook* *rootlet-redefinition-hook*)")} {
    // Protect private helpers before revoking host capabilities.
    detail::GcProtection const safe_format{scheme_.get(),
                                           detail::prepare_safe_format(scheme_.get())};
    detail::GcProtection const loader_factory{scheme_.get(),
                                              detail::prepare_loader_factory(scheme_.get())};
    detail::GcProtection const disabled{scheme_.get(),
                                        detail::prepare_disabled_operation(scheme_.get())};

    detail::restrict_global_environment(*scheme_, disabled.get());

    detail::install_binding(scheme_.get(), "format", safe_format.get());
    s7_eval_c_string(scheme_.get(), detail::value_operations);
    bindings_.install(loader_factory.get(), error_handler_.get());
}
Interpreter::~Interpreter() = default;

auto Interpreter::evaluate_ast(std::string_view const expression, ioj::s7::AstLimits const limits)
    -> ioj::s7::Ast {
    return impl_->ast(impl_->evaluate_value(expression), limits);
}

auto Interpreter::import_ast(S7Sources& sources,
                             std::string_view directory,
                             std::string_view path,
                             char const* export_name,
                             S7FileIndex* source) -> Ast {
    return impl_->ast(impl_->bindings_.import_value(sources, directory, path, export_name, source),
                      {});
}

auto Interpreter::import_source_ast(S7Sources& sources,
                                    std::string_view source,
                                    char const* export_name,
                                    AstLimits limits) -> Ast {
    return impl_->ast(impl_->bindings_.import_source_value(sources, source, export_name), limits);
}

auto Interpreter::Impl::ast(s7_pointer value, AstLimits limits) -> Ast {
    require(value != nullptr, "Missing S7 result");
    detail::GcProtection const protection{scheme_.get(), value};
    return detail::materialize_ast(*scheme_, value, limits);
}

auto Interpreter::evaluate(std::string_view const expression) -> std::string {
    auto const value{impl_->evaluate_value(expression)};
    detail::GcProtection const protection{impl_->scheme_.get(), value};
    return detail::object_to_string(impl_->scheme_.get(), value);
}

auto Interpreter::Impl::evaluate_value(std::string_view expression) -> s7_pointer {
    require(std::in_range<s7_int>(expression.size()), "S7 source too large");
    auto const* const source{expression.empty() ? "" : expression.data()};
    auto const source_value{
        s7_make_string_with_length(scheme_.get(), source, static_cast<s7_int>(expression.size()))};
    s7_define(scheme_.get(), s7_rootlet(scheme_.get()), source_symbol_, source_value);

    auto const result{s7_call(
        scheme_.get(), evaluation_body_.get(), s7_list(scheme_.get(), 1, error_handler_.get()))};
    require(result != nullptr, "Missing S7 result");
    return result;
}
}
