#include <ioj/expected.h>

#include <lispb/diagnostics.h>
#include <lispb/strings.h>
#include <lispb/syntax/evaluator.h>
#include <lispb/syntax/forms.h>
#include <lispb/syntax/reader.h>
#include <lispb/syntax/sources.h>
#include <lispb/syntax/tokens.h>

#include <algorithm>
#include <format>
#include <iterator>
#include <utility>
#include <vector>

namespace lispb {
namespace {
auto macro_definition(Diagnostics& diagnostics,
                      Sources const& sources,
                      Tokens const& tokens,
                      Forms const& forms,
                      FormId form) -> ErrorOr<MacroDefinition> {
    using Result = ErrorOr<MacroDefinition>;

    if (forms.children(form).size() != 4 || !forms.is_bare(tokens, forms.child(form, 1)) ||
        !forms.is_list(tokens, forms.child(form, 2))) {
        return ioj::err<Result>(
            diagnostics.add<DiagnosticKind::expected_defmacro_name_parameters_expression>(
                forms.token_span(tokens, form)));
    }
    if (!tokens.spelling(forms.token(forms.child(form, 1))).macro_name()) {
        return ioj::err<Result>(
            diagnostics.add<DiagnosticKind::macro_name_must_start_with_a_lowercase_letter_and_not>(
                forms.token_span(tokens, form)));
    }
    MacroDefinition result;
    auto parameters{forms.children(forms.child(form, 2))};
    for (std::size_t i{}; i < parameters.size(); ++i) {
        bool variadic{tokens.keyword(forms.token(parameters[i])) == LanguageKeyword::rest};
        if (variadic) {
            if (i + 2 != parameters.size()) {
                return ioj::err<Result>(
                    diagnostics.add<DiagnosticKind::rest_requires_one_final_parameter>(
                        forms.token_span(tokens, form)));
            }
            ++i;
        }
        auto parameter{parameters[i]};
        auto id{tokens.identifier(forms.token(parameter))};
        if (!forms.is_bare(tokens, parameter) ||
            tokens.keyword(forms.token(parameter)) == LanguageKeyword::rest ||
            std::ranges::contains(result.parameters, id)) {
            return ioj::err<Result>(
                diagnostics.add<DiagnosticKind::invalid_or_duplicate_macro_parameter>(
                    forms.token_span(tokens, parameter)));
        }
        if (variadic) {
            result.rest = id;
        } else {
            result.parameters.push_back(id);
        }
    }
    result.body = forms.child(form, 3);
    return ioj::ok<Result>(std::move(result));
}

class Expander {
  public:
    auto expression(Diagnostics& diagnostics,
                    Sources& sources,
                    Tokens& tokens,
                    Forms& forms,
                    Evaluator& evaluator,
                    FormId form) -> ErrorOr<FormId> {
        using Result = ErrorOr<FormId>;

        std::vector<FormId> output;
        if (auto error{expand(diagnostics, sources, tokens, forms, evaluator, form, 0, {}, output)};
            error.value) {
            return ioj::err<Result>(FailureId::make(error));
        }

        if (output.size() != 1) {
            return ioj::err<Result>(
                diagnostics.add<DiagnosticKind::expected_exactly_one_expanded_expression>(
                    forms.token_span(tokens, form)));
        }
        return ioj::ok<Result>(output.front());
    }

    auto run(Diagnostics& diagnostics,
             Sources& sources,
             Tokens& tokens,
             Forms& forms,
             Evaluator& evaluator,
             HandleRange roots) -> ErrorOr<HandleRange> {
        using Result = ErrorOr<HandleRange>;

        std::vector<FormId> output;
        std::vector<BindingId> values;
        for (auto form : forms.items(roots)) {
            auto kind{forms.head_keyword(tokens, form)};
            if (kind == LanguageKeyword::macro || kind == LanguageKeyword::definition) {
                if (forms.children(form).size() !=
                        (kind == LanguageKeyword::definition ? 3u : 4u) ||
                    !forms.is_bare(tokens, forms.child(form, 1))) {
                    return ioj::err<Result>(
                        diagnostics.add<DiagnosticKind::invalid_binding_declaration>(
                            forms.token_span(tokens, form)));
                }
                auto name{tokens.identifier(forms.token(forms.child(form, 1)))};
                auto file{forms.token_span(tokens, form).file};
                if (kind == LanguageKeyword::definition) {
                    auto bind_result{evaluator.bind(diagnostics,
                                                    sources,
                                                    tokens,
                                                    forms,
                                                    file,
                                                    name,
                                                    BindingKind::value,
                                                    forms.child(form, 2))};
                    if (!bind_result) {
                        return ioj::err<Result>(bind_result.error());
                    }
                    values.push_back((*bind_result));
                } else {
                    auto macro_definition_result{
                        macro_definition(diagnostics, sources, tokens, forms, form)};
                    if (!macro_definition_result) {
                        return ioj::err<Result>(macro_definition_result.error());
                    }
                    if (auto error{evaluator.bind_macro(diagnostics,
                                                        sources,
                                                        tokens,
                                                        forms,
                                                        file,
                                                        name,
                                                        form,
                                                        (*std::move(macro_definition_result)))};
                        error.value) {
                        return ioj::err<Result>(FailureId::make(error));
                    }
                }
            } else {
                output.push_back(form);
            }
        }
        for (auto id : values) {
            auto resolve_result{evaluator.resolve(diagnostics, sources, tokens, forms, id)};
            if (!resolve_result) {
                return ioj::err<Result>(resolve_result.error());
            }
        }
        std::vector<FormId> expanded;
        for (auto form : output) {
            if (auto error{
                    expand(diagnostics, sources, tokens, forms, evaluator, form, 0, {}, expanded)};
                error.value) {
                return ioj::err<Result>(FailureId::make(error));
            }
        }
        return ioj::ok<Result>(forms.range(expanded));
    }
  private:
    auto traced_syntax(Tokens const& tokens, Forms& forms, FormId form, ExpansionId trace)
        -> FormId {
        if (!trace.value) {
            return form;
        }
        if (!forms.is_list(tokens, form)) {
            return forms.add_leaf(tokens, forms.token(form), trace);
        }

        auto const count{forms.children(form).size()};
        std::vector<FormId> children;
        children.reserve(count);
        for (std::size_t i{}; i < count; ++i) {
            children.push_back(traced_syntax(tokens, forms, forms.child(form, i), trace));
        }
        auto closing{forms.closing_span(tokens, form)};
        closing.expansion = trace;
        return forms.add_list(tokens, forms.token(form), children, closing);
    }

    auto evaluate_macro(Diagnostics& diagnostics,
                        Sources& sources,
                        Tokens& tokens,
                        Forms& forms,
                        Evaluator& evaluator,
                        FormId form,
                        BindingId id,
                        ExpansionId& expansion) -> ErrorOr<FormId> {
        using Result = ErrorOr<FormId>;

        auto const count{forms.children(form).size()};
        auto const head{forms.head(sources.strings(), tokens, form)};
        auto const name{tokens.identifier(forms.token(forms.child(form, 0)))};
        auto const& definition{evaluator.macro(id)};
        auto const parameter_count{definition.parameters.size()};
        if (count <= parameter_count || (!definition.rest.value && count != parameter_count + 1)) {
            return ioj::err<Result>(diagnostics.add<DiagnosticKind::macro_expects_arguments>(
                forms.token_span(tokens, form), head, parameter_count));
        }
        std::vector<Binding> bindings;
        for (std::uint32_t i{}; i < parameter_count; ++i) {
            bindings.push_back(
                {definition.parameters[i], evaluator.syntax_value(forms.child(form, i + 1))});
        }
        if (definition.rest.value) {
            auto tail{forms.children(form).subspan(parameter_count + 1)};
            std::vector<FormId> arguments{tail.begin(), tail.end()};
            auto list{forms.add_list(
                tokens, forms.token(form), arguments, forms.closing_span(tokens, form))};
            bindings.push_back({definition.rest, evaluator.syntax_value(list)});
        }
        auto invocation{forms.token_span(tokens, form)};
        if (expansion.value) {
            invocation.expansion = expansion;
        }
        auto body{definition.body};
        expansion = sources.add_expansion(name, invocation, forms.token_span(tokens, body));
        auto value_result{
            evaluator.evaluate(diagnostics, sources, tokens, forms, body, {bindings})};
        if (!value_result) {
            return ioj::err<Result>(value_result.error());
        }
        auto const value{(*value_result)};
        if (value.kind() != ValueKind::syntax) {
            return ioj::err<Result>(diagnostics.add<DiagnosticKind::macro_must_return_syntax>(
                forms.token_span(tokens, body)));
        }
        return ioj::ok<Result>(evaluator.quoted(value));
    }

    auto expand(Diagnostics& diagnostics,
                Sources& sources,
                Tokens& tokens,
                Forms& forms,
                Evaluator& evaluator,
                FormId form,
                unsigned depth,
                ExpansionId trace,
                std::vector<FormId>& output) -> DiagnosticId {
        auto const failure{expand_into(
            diagnostics, sources, tokens, forms, evaluator, form, depth, trace, output)};
        if (failure.value && trace.value && !diagnostics.span(failure).expansion.value) {
            diagnostics.set_expansion(failure, trace);
        }
        return failure;
    }

    auto expand_into(Diagnostics& diagnostics,
                     Sources& sources,
                     Tokens& tokens,
                     Forms& forms,
                     Evaluator& evaluator,
                     FormId form,
                     unsigned depth,
                     ExpansionId& trace,
                     std::vector<FormId>& output) -> DiagnosticId {
        while (true) {
            if ((trace.value && ++steps_ > 100000) || depth > 128) {
                return diagnostics
                    .add<DiagnosticKind::recursive_macro_expansion_or_expansion_limit_exceeded>(
                        forms.token_span(tokens, form));
            }
            auto head{forms.head_keyword(tokens, form)};
            if (!forms.is_list(tokens, form)) {
                output.push_back(trace.value ? forms.add_leaf(tokens, forms.token(form), trace)
                                             : form);
                return {};
            }
            if (head == LanguageKeyword::quote || head == LanguageKeyword::quasiquote ||
                head == LanguageKeyword::for_list) {
                output.push_back(traced_syntax(tokens, forms, form, trace));
                return {};
            }
            if (head == LanguageKeyword::unquote || head == LanguageKeyword::unquote_splicing) {
                return diagnostics.add<DiagnosticKind::unquote_outside_quasiquote>(
                    forms.token_span(tokens, form));
            }
            if ((head && is_file_form(*head)) || head == LanguageKeyword::include) {
                return diagnostics
                    .add<DiagnosticKind::
                             unexpected_binding_form_define_defmacro_import_and_export_are_top>(
                        forms.token_span(tokens, form));
            }
            auto count{forms.children(form).size()};
            if (head == LanguageKeyword::splice) {
                for (std::size_t i{1}; i < count; ++i) {
                    if (auto error{expand(diagnostics,
                                          sources,
                                          tokens,
                                          forms,
                                          evaluator,
                                          forms.child(form, i),
                                          depth,
                                          trace,
                                          output)};
                        error.value) {
                        return error;
                    }
                }
                return {};
            }
            auto const name{forms.head_symbol(tokens, form)};
            if (!name.value) {
                break;
            }
            auto id{evaluator.lookup(forms.token_span(tokens, forms.child(form, 0)).file, name)};
            if (!id || evaluator.binding(*id).kind != BindingKind::macro) {
                break;
            }

            auto evaluate_macro_result{
                evaluate_macro(diagnostics, sources, tokens, forms, evaluator, form, *id, trace)};
            if (!evaluate_macro_result) {
                return evaluate_macro_result.error();
            }
            form = (*evaluate_macro_result);
            ++depth;
        }

        auto const count{forms.children(form).size()};
        auto const start{output.size()};
        for (std::size_t i{}; i < count; ++i) {
            if (auto error{expand(diagnostics,
                                  sources,
                                  tokens,
                                  forms,
                                  evaluator,
                                  forms.child(form, i),
                                  depth,
                                  trace,
                                  output)};
                error.value) {
                return error;
            }
        }

        auto const children{std::span{output}.subspan(start)};
        auto result{form};
        if (trace.value || !std::ranges::equal(children, forms.children(form))) {
            auto closing{forms.closing_span(tokens, form)};
            if (trace.value) {
                closing.expansion = trace;
            }
            result = forms.add_list(tokens, forms.token(form), children, closing);
        }
        output.resize(start);
        output.push_back(result);
        return {};
    }
    std::size_t steps_{};
};
}

auto expand_expression(Diagnostics& diagnostics,
                       Sources& sources,
                       Tokens& tokens,
                       Forms& forms,
                       Evaluator& evaluator,
                       FormId form) -> ErrorOr<FormId> {
    return Expander{}.expression(diagnostics, sources, tokens, forms, evaluator, form);
}

auto expand_forms(Diagnostics& diagnostics,
                  Sources& sources,
                  Tokens& tokens,
                  Forms& forms,
                  Evaluator& evaluator,
                  HandleRange roots) -> ErrorOr<HandleRange> {
    return Expander{}.run(diagnostics, sources, tokens, forms, evaluator, roots);
}
}
