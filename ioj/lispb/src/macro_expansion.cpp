

#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/evaluator.h>
#include <lispb/forms.h>
#include <lispb/macro_expansions.h>
#include <lispb/sources.h>
#include <lispb/strings.h>
#include <lispb/syntax_indices.h>
#include <lispb/tokens.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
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

    if (!forms.is_list(tokens, forms.child(form, 2))) {
        return err<Result>(
            diagnostics.add<DiagnosticKind::ExpectedDefmacroNameParametersExpression>(
                forms.token_span(tokens, form)));
    }

    auto const keyword{tokens.keyword(forms.token(forms.child(form, 1)))};
    if (keyword && is_reserved_macro_name(*keyword)) {
        return err<Result>(
            diagnostics.add<DiagnosticKind::InvalidMacroName>(forms.token_span(tokens, form)));
    }

    MacroDefinition result;
    auto parameters{forms.children(forms.child(form, 2))};

    for (std::size_t i{}; i < parameters.size(); ++i) {
        bool variadic{tokens.keyword(forms.token(parameters[i])) == LanguageKeyword::Rest};
        if (variadic) {
            if (i + 2 != parameters.size()) {
                return err<Result>(diagnostics.add<DiagnosticKind::RestRequiresOneFinalParameter>(
                    forms.token_span(tokens, form)));
            }

            ++i;
        }

        auto parameter{parameters[i]};
        auto id{tokens.identifier(forms.token(parameter))};
        if (!forms.is_bare(tokens, parameter) ||
            tokens.keyword(forms.token(parameter)) == LanguageKeyword::Rest ||
            std::ranges::contains(result.parameters, id)) {
            return err<Result>(diagnostics.add<DiagnosticKind::InvalidOrDuplicateMacroParameter>(
                forms.token_span(tokens, parameter)));
        }

        RETURN_IF_ERROR(
            forms.identifier(diagnostics, sources, tokens, parameter, "macro parameter"));
        if (variadic) {
            result.rest = id;
        } else {
            result.parameters.push_back(id);
        }
    }

    result.body = forms.child(form, 3);
    return ok<Result>(std::move(result));
}

}

auto Evaluator::bind_macros(std::span<FormSpan const> root_form_spans,
                            std::span<StringId const> module_names) -> DiagnosticId {
    using Result = DiagnosticId;

    for (auto root_form_span : root_form_spans) {
        for (auto form : forms_.ids(root_form_span)) {
            auto const kind{forms_.head_keyword(tokens_, form)};
            if (kind != LanguageKeyword::Macro && kind != LanguageKeyword::ImportNames) {
                continue;
            }

            auto const file{forms_.token_span(tokens_, form).file};
            auto const children{forms_.children(form)};
            if (kind == LanguageKeyword::ImportNames) {
                if (module_names.empty()) {
                    continue;
                }

                if (children.size() < 3) {
                    return diagnostics_.add<DiagnosticKind::ExpectedImportModuleName>(
                        forms_.token_span(tokens_, form));
                }

                auto module{
                    forms_.text_id(diagnostics_, sources_, tokens_, children[1], "import module")};
                RETURN_IF_ERROR(module);

                auto const provider{std::ranges::find(module_names, *module)};
                if (provider == module_names.end()) {
                    return diagnostics_.add<DiagnosticKind::UnknownLispbModule>(
                        forms_.token_span(tokens_, children[1]), sources_.strings().view(*module));
                }

                SourceFileId const source{
                    static_cast<std::uint32_t>(provider - module_names.begin())};
                for (auto requested : children.subspan(2)) {
                    auto name{forms_.identifier(
                        diagnostics_, sources_, tokens_, requested, "import name")};
                    RETURN_IF_ERROR(name);

                    imports_.push_back({file, source, *name, requested});
                }

                continue;
            }

            if (children.size() != 4 || !forms_.is_bare(tokens_, children[1])) {
                return diagnostics_.add<DiagnosticKind::InvalidBindingDeclaration>(
                    forms_.token_span(tokens_, form));
            }

            auto name{forms_.identifier(diagnostics_, sources_, tokens_, children[1], "binding")};
            RETURN_IF_ERROR(name);
            auto definition{macro_definition(diagnostics_, sources_, tokens_, forms_, form)};
            RETURN_IF_ERROR(definition);

            FileBinding binding{file, *name, form, LanguageKeyword::Macro};
            binding.macro_index = static_cast<std::uint32_t>(macros_.size());
            macros_.push_back(std::move(*definition));
            RETURN_IF_ERROR(bind(binding));
        }
    }

    return {};
}

auto Evaluator::expand_macros(std::span<FormSpan> root_form_spans, std::vector<FormId>& definitions)
    -> DiagnosticId {
    using Result = DiagnosticId;

    std::vector<FormId> expanded_ids;
    for (auto& root_form_span : root_form_spans) {
        expanded_ids.clear();
        std::size_t steps{};
        for (std::uint32_t i{}; i < root_form_span.count; ++i) {
            auto const form{forms_.ids(root_form_span)[i]};
            auto const kind{forms_.head_keyword(tokens_, form)};
            if (kind == LanguageKeyword::Macro || kind == LanguageKeyword::ImportNames) {
                continue;
            }

            if (kind != LanguageKeyword::Definition) {
                RETURN_IF_ERROR(expand_form(form, 0, {}, expanded_ids, steps));
                continue;
            }

            if (forms_.children(form).size() != 3) {
                definitions.push_back(form);
                continue;
            }

            auto const expression{forms_.child(form, 2)};
            RETURN_IF_ERROR(expand_form(expression, 0, {}, expanded_ids, steps, true));
            auto const expanded{expanded_ids.back()};
            expanded_ids.pop_back();

            auto declaration{form};
            if (expanded != expression) {
                std::array const children{forms_.child(form, 0), forms_.child(form, 1), expanded};
                declaration = forms_.add_list(
                    tokens_, forms_.token(form), children, forms_.closing_span(tokens_, form));
            }

            definitions.push_back(declaration);
        }

        root_form_span = forms_.append_ids(expanded_ids);
    }

    return {};
}

auto Evaluator::traced_syntax(FormId form, ExpansionId trace) -> FormId {
    if (trace == ExpansionId{}) {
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

auto Evaluator::evaluate_macro(FormId form,
                               MacroDefinition const& definition,
                               ExpansionId& expansion) -> ErrorOr<FormId> {
    using Result = ErrorOr<FormId>;

    auto const count{forms_.children(form).size()};
    auto const head{forms_.head(sources_.strings(), tokens_, form)};
    auto const name{tokens_.identifier(forms_.token(forms_.child(form, 0)))};

    auto const parameter_count{definition.parameters.size()};
    if (count <= parameter_count || (!definition.rest.value && count != parameter_count + 1)) {
        return err<Result>(diagnostics_.add<DiagnosticKind::MacroExpectsArguments>(
            forms_.token_span(tokens_, form), head, parameter_count));
    }

    std::vector<Binding> bindings;

    for (std::uint32_t i{}; i < parameter_count; ++i) {
        bindings.push_back({definition.parameters[i], syntax_value(forms_.child(form, i + 1))});
    }

    if (definition.rest.value) {
        auto tail{forms_.children(form).subspan(parameter_count + 1)};
        std::vector<FormId> arguments{tail.begin(), tail.end()};
        auto list{forms_.add_list(
            tokens_, forms_.token(form), arguments, forms_.closing_span(tokens_, form))};
        bindings.push_back({definition.rest, syntax_value(list)});
    }

    auto invocation{forms_.token_span(tokens_, form)};
    if (expansion != ExpansionId{}) {
        invocation.expansion = expansion;
    }

    auto body{definition.body};
    expansion = expansions_.add(name, invocation, forms_.token_span(tokens_, body));

    auto value_result{evaluate(body, {bindings, nullptr, EvaluationContext::macro_body})};
    RETURN_IF_ERROR(value_result);
    auto const value{*value_result};
    if (value.kind() != ValueKind::Syntax) {
        return err<Result>(diagnostics_.add<DiagnosticKind::MacroMustReturnSyntax>(
            forms_.token_span(tokens_, body)));
    }

    return ok<Result>(quoted(value));
}

auto Evaluator::expand_form(FormId form,
                            unsigned depth,
                            ExpansionId trace,
                            std::vector<FormId>& output,
                            std::size_t& steps,
                            bool single_expression) -> DiagnosticId {
    auto const failure{expand_into(form, depth, trace, output, steps, single_expression)};
    if (failure != DiagnosticId{} && trace != ExpansionId{} &&
        diagnostics_.span(failure).expansion == ExpansionId{}) {
        diagnostics_.set_expansion(failure, trace);
    }

    return failure;
}

auto Evaluator::expand_into(FormId form,
                            unsigned depth,
                            ExpansionId& trace,
                            std::vector<FormId>& output,
                            std::size_t& steps,
                            bool single_expression) -> DiagnosticId {
    using Result = DiagnosticId;

    while (true) {
        if ((trace != ExpansionId{} && ++steps > 100000) || depth > 128) {
            return diagnostics_
                .add<DiagnosticKind::RecursiveMacroExpansionOrExpansionLimitExceeded>(
                    forms_.token_span(tokens_, form));
        }

        auto head{forms_.head_keyword(tokens_, form)};
        if (!forms_.is_list(tokens_, form)) {
            output.push_back(trace != ExpansionId{}
                                 ? forms_.add_leaf(tokens_, forms_.token(form), trace)
                                 : form);
            return {};
        }

        if (head == LanguageKeyword::Quote || head == LanguageKeyword::Quasiquote ||
            head == LanguageKeyword::ForList) {
            output.push_back(traced_syntax(form, trace));
            return {};
        }

        if (head == LanguageKeyword::Unquote || head == LanguageKeyword::UnquoteSplicing) {
            return diagnostics_.add<DiagnosticKind::UnquoteOutsideQuasiquote>(
                forms_.token_span(tokens_, form));
        }

        if ((head && is_file_form(*head)) || head == LanguageKeyword::Include) {
            return diagnostics_.add<DiagnosticKind::UnexpectedBindingForm>(
                forms_.token_span(tokens_, form));
        }

        auto count{forms_.children(form).size()};
        if (head == LanguageKeyword::Splice) {
            if (single_expression) {
                return diagnostics_.add<DiagnosticKind::SpliceRequiresASiblingExpansionContext>(
                    forms_.span(tokens_, form));
            }

            for (std::size_t i{1}; i < count; ++i) {
                RETURN_IF_ERROR(expand_form(forms_.child(form, i), depth, trace, output, steps));
            }

            return {};
        }

        auto const name{forms_.head_symbol(tokens_, form)};
        if (!name.value) {
            break;
        }

        auto const binding{lookup(forms_.token_span(tokens_, forms_.child(form, 0)).file, name)};
        if (!binding || binding->keyword != LanguageKeyword::Macro) {
            break;
        }

        ASSIGN_OR_RETURN(form, evaluate_macro(form, macros_[binding->macro_index], trace));
        ++depth;
    }

    auto const count{forms_.children(form).size()};
    auto const start{output.size()};

    for (std::size_t i{}; i < count; ++i) {
        RETURN_IF_ERROR(expand_form(forms_.child(form, i), depth, trace, output, steps));
    }

    auto const children{std::span{output}.subspan(start)};
    auto result{form};

    if (trace != ExpansionId{} || !std::ranges::equal(children, forms_.children(form))) {
        auto closing{forms_.closing_span(tokens_, form)};
        if (trace != ExpansionId{}) {
            closing.expansion = trace;
        }

        result = forms_.add_list(tokens_, forms_.token(form), children, closing);
    }

    output.resize(start);
    output.push_back(result);

    return {};
}
}
