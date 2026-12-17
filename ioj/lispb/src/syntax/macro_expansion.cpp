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
            diagnostics.add<DiagnosticKind::invalid_macro_name>(forms.token_span(tokens, form)));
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
    Expander(Diagnostics& diagnostics,
             Sources& sources,
             Tokens& tokens,
             Forms& forms,
             Evaluator& evaluator)
        : diagnostics_{diagnostics}
        , sources_{sources}
        , tokens_{tokens}
        , forms_{forms}
        , evaluator_{evaluator} {}

    auto expression(FormId form) -> ErrorOr<FormId> {
        using Result = ErrorOr<FormId>;

        std::vector<FormId> output;
        if (auto error{expand(form, 0, {}, output)}; error.value) {
            return ioj::err<Result>(FailureId::make(error));
        }

        if (output.size() != 1) {
            return ioj::err<Result>(
                diagnostics_.add<DiagnosticKind::expected_exactly_one_expanded_expression>(
                    forms_.token_span(tokens_, form)));
        }
        return ioj::ok<Result>(output.front());
    }

    auto run(HandleRange roots) -> ErrorOr<HandleRange> {
        using Result = ErrorOr<HandleRange>;

        std::vector<FormId> output;
        std::vector<BindingId> values;
        for (auto form : forms_.items(roots)) {
            auto kind{forms_.head_keyword(tokens_, form)};
            if (kind == LanguageKeyword::macro || kind == LanguageKeyword::definition) {
                if (forms_.children(form).size() !=
                        (kind == LanguageKeyword::definition ? 3u : 4u) ||
                    !forms_.is_bare(tokens_, forms_.child(form, 1))) {
                    return ioj::err<Result>(
                        diagnostics_.add<DiagnosticKind::invalid_binding_declaration>(
                            forms_.token_span(tokens_, form)));
                }
                auto name{tokens_.identifier(forms_.token(forms_.child(form, 1)))};
                auto file{forms_.token_span(tokens_, form).file};
                if (kind == LanguageKeyword::definition) {
                    auto bind_result{evaluator_.bind(diagnostics_,
                                                     sources_,
                                                     tokens_,
                                                     forms_,
                                                     file,
                                                     name,
                                                     BindingKind::value,
                                                     forms_.child(form, 2))};
                    if (!bind_result) {
                        return ioj::err<Result>(bind_result.error());
                    }
                    values.push_back(*bind_result);
                } else {
                    auto macro_definition_result{
                        macro_definition(diagnostics_, tokens_, forms_, form)};
                    if (!macro_definition_result) {
                        return ioj::err<Result>(macro_definition_result.error());
                    }
                    if (auto error{evaluator_.bind_macro(diagnostics_,
                                                         sources_,
                                                         tokens_,
                                                         forms_,
                                                         file,
                                                         name,
                                                         form,
                                                         std::move(*macro_definition_result))};
                        error.value) {
                        return ioj::err<Result>(FailureId::make(error));
                    }
                }
            } else {
                output.push_back(form);
            }
        }
        for (auto id : values) {
            auto resolve_result{evaluator_.resolve(diagnostics_, sources_, tokens_, forms_, id)};
            if (!resolve_result) {
                return ioj::err<Result>(resolve_result.error());
            }
        }
        std::vector<FormId> expanded;
        for (auto form : output) {
            if (auto error{expand(form, 0, {}, expanded)}; error.value) {
                return ioj::err<Result>(FailureId::make(error));
            }
        }
        return ioj::ok<Result>(forms_.range(expanded));
    }
  private:
    auto traced_syntax(FormId form, ExpansionId trace) -> FormId {
        if (!trace.value) {
            return form;
        }
        if (!forms_.is_list(tokens_, form)) {
            return forms_.add_leaf(tokens_, forms_.token(form), trace);
        }

        auto const count{forms_.children(form).size()};
        std::vector<FormId> children;
        children.reserve(count);
        for (std::size_t i{}; i < count; ++i) {
            children.push_back(traced_syntax(forms_.child(form, i), trace));
        }
        auto closing{forms_.closing_span(tokens_, form)};
        closing.expansion = trace;
        return forms_.add_list(tokens_, forms_.token(form), children, closing);
    }

    auto evaluate_macro(FormId form, BindingId id, ExpansionId& expansion) -> ErrorOr<FormId> {
        using Result = ErrorOr<FormId>;

        auto const count{forms_.children(form).size()};
        auto const head{forms_.head(sources_.strings(), tokens_, form)};
        auto const name{tokens_.identifier(forms_.token(forms_.child(form, 0)))};
        auto const& definition{evaluator_.macro(id)};
        auto const parameter_count{definition.parameters.size()};
        if (count <= parameter_count || (!definition.rest.value && count != parameter_count + 1)) {
            return ioj::err<Result>(diagnostics_.add<DiagnosticKind::macro_expects_arguments>(
                forms_.token_span(tokens_, form), head, parameter_count));
        }
        std::vector<Binding> bindings;
        for (std::uint32_t i{}; i < parameter_count; ++i) {
            bindings.push_back(
                {definition.parameters[i], evaluator_.syntax_value(forms_.child(form, i + 1))});
        }
        if (definition.rest.value) {
            auto tail{forms_.children(form).subspan(parameter_count + 1)};
            std::vector<FormId> arguments{tail.begin(), tail.end()};
            auto list{forms_.add_list(
                tokens_, forms_.token(form), arguments, forms_.closing_span(tokens_, form))};
            bindings.push_back({definition.rest, evaluator_.syntax_value(list)});
        }
        auto invocation{forms_.token_span(tokens_, form)};
        if (expansion.value) {
            invocation.expansion = expansion;
        }
        auto body{definition.body};
        expansion = sources_.add_expansion(name, invocation, forms_.token_span(tokens_, body));
        auto value_result{
            evaluator_.evaluate(diagnostics_, sources_, tokens_, forms_, body, {bindings})};
        if (!value_result) {
            return ioj::err<Result>(value_result.error());
        }
        auto const value{*value_result};
        if (value.kind() != ValueKind::syntax) {
            return ioj::err<Result>(diagnostics_.add<DiagnosticKind::macro_must_return_syntax>(
                forms_.token_span(tokens_, body)));
        }
        return ioj::ok<Result>(evaluator_.quoted(value));
    }

    auto expand(FormId form, unsigned depth, ExpansionId trace, std::vector<FormId>& output)
        -> DiagnosticId {
        auto const failure{expand_into(form, depth, trace, output)};
        if (failure.value && trace.value && !diagnostics_.span(failure).expansion.value) {
            diagnostics_.set_expansion(failure, trace);
        }
        return failure;
    }

    auto expand_into(FormId form, unsigned depth, ExpansionId& trace, std::vector<FormId>& output)
        -> DiagnosticId {
        while (true) {
            if ((trace.value && ++steps_ > 100000) || depth > 128) {
                return diagnostics_
                    .add<DiagnosticKind::recursive_macro_expansion_or_expansion_limit_exceeded>(
                        forms_.token_span(tokens_, form));
            }
            auto head{forms_.head_keyword(tokens_, form)};
            if (!forms_.is_list(tokens_, form)) {
                output.push_back(trace.value ? forms_.add_leaf(tokens_, forms_.token(form), trace)
                                             : form);
                return {};
            }
            if (head == LanguageKeyword::quote || head == LanguageKeyword::quasiquote ||
                head == LanguageKeyword::for_list) {
                output.push_back(traced_syntax(form, trace));
                return {};
            }
            if (head == LanguageKeyword::unquote || head == LanguageKeyword::unquote_splicing) {
                return diagnostics_.add<DiagnosticKind::unquote_outside_quasiquote>(
                    forms_.token_span(tokens_, form));
            }
            if ((head && is_file_form(*head)) || head == LanguageKeyword::include) {
                return diagnostics_
                    .add<DiagnosticKind::
                             unexpected_binding_form_define_defmacro_import_and_export_are_top>(
                        forms_.token_span(tokens_, form));
            }
            auto count{forms_.children(form).size()};
            if (head == LanguageKeyword::splice) {
                for (std::size_t i{1}; i < count; ++i) {
                    if (auto error{expand(forms_.child(form, i), depth, trace, output)};
                        error.value) {
                        return error;
                    }
                }
                return {};
            }
            auto const name{forms_.head_symbol(tokens_, form)};
            if (!name.value) {
                break;
            }
            auto id{
                evaluator_.lookup(forms_.token_span(tokens_, forms_.child(form, 0)).file, name)};
            if (!id || evaluator_.binding(*id).kind != BindingKind::macro) {
                break;
            }

            auto evaluate_macro_result{evaluate_macro(form, *id, trace)};
            if (!evaluate_macro_result) {
                return evaluate_macro_result.error();
            }
            form = *evaluate_macro_result;
            ++depth;
        }

        auto const count{forms_.children(form).size()};
        auto const start{output.size()};
        for (std::size_t i{}; i < count; ++i) {
            if (auto error{expand(forms_.child(form, i), depth, trace, output)}; error.value) {
                return error;
            }
        }

        auto const children{std::span{output}.subspan(start)};
        auto result{form};
        if (trace.value || !std::ranges::equal(children, forms_.children(form))) {
            auto closing{forms_.closing_span(tokens_, form)};
            if (trace.value) {
                closing.expansion = trace;
            }
            result = forms_.add_list(tokens_, forms_.token(form), children, closing);
        }
        output.resize(start);
        output.push_back(result);
        return {};
    }
    Diagnostics& diagnostics_;
    Sources& sources_;
    Tokens& tokens_;
    Forms& forms_;
    Evaluator& evaluator_;
    std::size_t steps_{};
};
}

auto expand_expression(Diagnostics& diagnostics,
                       Sources& sources,
                       Tokens& tokens,
                       Forms& forms,
                       Evaluator& evaluator,
                       FormId form) -> ErrorOr<FormId> {
    return Expander{diagnostics, sources, tokens, forms, evaluator}.expression(form);
}

auto expand_forms(Diagnostics& diagnostics,
                  Sources& sources,
                  Tokens& tokens,
                  Forms& forms,
                  Evaluator& evaluator,
                  HandleRange roots) -> ErrorOr<HandleRange> {
    return Expander{diagnostics, sources, tokens, forms, evaluator}.run(roots);
}
}
