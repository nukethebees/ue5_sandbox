#include <lispb/diagnostics.h>
#include <lispb/strings.h>
#include <lispb/syntax/evaluator.h>
#include <lispb/syntax/reader.h>
#include <lispb/syntax/source_error.h>
#include <lispb/syntax/sources.h>
#include <lispb/syntax/syntax.h>

#include <algorithm>
#include <format>
#include <iterator>
#include <vector>

namespace lispb {
namespace {
auto macro_definition(Syntax const& syntax, FormId form) -> MacroDefinition {
    if (syntax.children(form).size() != 4 || !syntax.is_bare(syntax.child(form, 1)) ||
        !syntax.is_list(syntax.child(form, 2))) {
        syntax.fail(form, "expected (defmacro name (parameters...) expression)");
    }
    if (!syntax.is_macro_name(syntax.child(form, 1))) {
        syntax.fail(form,
                    "macro name must start with a lowercase letter and not name a built-in form");
    }
    MacroDefinition result;
    auto parameters{syntax.children(syntax.child(form, 2))};
    for (std::size_t i{}; i < parameters.size(); ++i) {
        bool variadic{syntax.keyword(parameters[i]) == LanguageKeyword::rest};
        if (variadic) {
            if (i + 2 != parameters.size()) {
                syntax.fail(form, "&rest requires one final parameter");
            }
            ++i;
        }
        auto parameter{parameters[i]};
        auto id{syntax.identifier(parameter)};
        if (!syntax.is_bare(parameter) || syntax.keyword(parameter) == LanguageKeyword::rest ||
            std::ranges::contains(result.parameters, id)) {
            syntax.fail(parameter, "invalid or duplicate macro parameter");
        }
        if (variadic) {
            result.rest = id;
        } else {
            result.parameters.push_back(id);
        }
    }
    result.body = syntax.child(form, 3);
    return result;
}

class Expander {
  public:
    auto expression(Syntax& syntax, Evaluator& evaluator, FormId form) -> FormId {
        std::vector<FormId> output;
        expand(syntax, evaluator, form, 0, {}, output);
        if (output.size() != 1) {
            syntax.fail(form, "expected exactly one expanded expression");
        }
        return output.front();
    }

    auto run(Syntax& syntax, Evaluator& evaluator, HandleRange roots) -> HandleRange {
        std::vector<FormId> output;
        std::vector<BindingId> values;
        for (auto form : syntax.forms(roots)) {
            auto kind{syntax.head_keyword(form)};
            if (kind == LanguageKeyword::macro || kind == LanguageKeyword::definition) {
                if (syntax.children(form).size() !=
                        (kind == LanguageKeyword::definition ? 3u : 4u) ||
                    !syntax.is_bare(syntax.child(form, 1))) {
                    syntax.fail(form, "invalid binding declaration");
                }
                auto name{syntax.identifier(syntax.child(form, 1))};
                auto file{syntax.token_span(form).file};
                if (kind == LanguageKeyword::definition) {
                    values.push_back(evaluator.bind(
                        syntax, file, name, BindingKind::value, syntax.child(form, 2)));
                } else {
                    evaluator.bind_macro(syntax, file, name, form, macro_definition(syntax, form));
                }
            } else {
                output.push_back(form);
            }
        }
        for (auto id : values) {
            evaluator.resolve(syntax, id);
        }
        std::vector<FormId> expanded;
        for (auto form : output) {
            expand(syntax, evaluator, form, 0, {}, expanded);
        }
        return syntax.range(expanded);
    }
  private:
    auto traced_syntax(Syntax& syntax, FormId form, ExpansionId trace) -> FormId {
        if (!trace.value) {
            return form;
        }
        if (!syntax.is_list(form)) {
            return syntax.add_leaf(syntax.token(form), trace);
        }

        auto const count{syntax.children(form).size()};
        std::vector<FormId> children;
        children.reserve(count);
        for (std::size_t i{}; i < count; ++i) {
            children.push_back(traced_syntax(syntax, syntax.child(form, i), trace));
        }
        auto closing{syntax.closing_span(form)};
        closing.expansion = trace;
        return syntax.add_list(syntax.token(form), children, closing);
    }

    auto evaluate_macro(Syntax& syntax,
                        Evaluator& evaluator,
                        FormId form,
                        BindingId id,
                        ExpansionId& expansion) -> FormId {
        auto const count{syntax.children(form).size()};
        auto const head{syntax.head(form)};
        auto const name{syntax.identifier(syntax.child(form, 0))};
        auto const& definition{evaluator.macro(id)};
        auto const parameter_count{definition.parameters.size()};
        if (count <= parameter_count || (!definition.rest.value && count != parameter_count + 1)) {
            syntax.fail(form,
                        std::format("macro '{}' expects {} arguments", head, parameter_count));
        }
        std::vector<Binding> bindings;
        for (std::uint32_t i{}; i < parameter_count; ++i) {
            bindings.push_back(
                {definition.parameters[i], evaluator.syntax_value(syntax.child(form, i + 1))});
        }
        if (definition.rest.value) {
            auto tail{syntax.children(form).subspan(parameter_count + 1)};
            std::vector<FormId> arguments{tail.begin(), tail.end()};
            auto list{syntax.add_list(syntax.token(form), arguments, syntax.closing_span(form))};
            bindings.push_back({definition.rest, evaluator.syntax_value(list)});
        }
        auto invocation{syntax.token_span(form)};
        if (expansion.value) {
            invocation.expansion = expansion;
        }
        auto body{definition.body};
        expansion = syntax.sources().add_expansion(name, invocation, syntax.token_span(body));
        auto const value{evaluator.evaluate(syntax, body, {bindings})};
        if (value.kind() != ValueKind::syntax) {
            syntax.fail(body, "macro must return syntax");
        }
        return evaluator.quoted(value);
    }

    void expand(Syntax& syntax,
                Evaluator& evaluator,
                FormId form,
                unsigned depth,
                ExpansionId trace,
                std::vector<FormId>& output) {
        try {
            expand_into(syntax, evaluator, form, depth, trace, output);
        } catch (SourceError const& error) {
            auto& diagnostics{syntax.sources().diagnostics()};
            if (!trace.value || diagnostics.span(error.diagnostic()).expansion.value) {
                throw;
            }

            diagnostics.set_expansion(error.diagnostic(), trace);
            throw SourceError{diagnostics, syntax.sources(), error.diagnostic()};
        }
    }

    void expand_into(Syntax& syntax,
                     Evaluator& evaluator,
                     FormId form,
                     unsigned depth,
                     ExpansionId& trace,
                     std::vector<FormId>& output) {
        while (true) {
            if ((trace.value && ++steps_ > 100000) || depth > 128) {
                syntax.fail(form, "recursive macro expansion or expansion limit exceeded");
            }
            auto head{syntax.head_keyword(form)};
            if (!syntax.is_list(form)) {
                output.push_back(trace.value ? syntax.add_leaf(syntax.token(form), trace) : form);
                return;
            }
            if (head == LanguageKeyword::quote || head == LanguageKeyword::quasiquote ||
                head == LanguageKeyword::for_list) {
                output.push_back(traced_syntax(syntax, form, trace));
                return;
            }
            if (head == LanguageKeyword::unquote || head == LanguageKeyword::unquote_splicing) {
                syntax.fail(form, "unquote outside quasiquote");
            }
            if ((head && is_file_form(*head)) || head == LanguageKeyword::include) {
                syntax.fail(form,
                            "unexpected binding form; define, defmacro, import and export are "
                            "top-level source declarations");
            }
            auto count{syntax.children(form).size()};
            if (head == LanguageKeyword::splice) {
                for (std::size_t i{1}; i < count; ++i) {
                    expand(syntax, evaluator, syntax.child(form, i), depth, trace, output);
                }
                return;
            }
            auto const name{syntax.head_symbol(form)};
            if (!name.value) {
                break;
            }
            auto id{evaluator.lookup(syntax.token_span(syntax.child(form, 0)).file, name)};
            if (!id || evaluator.binding(*id).kind != BindingKind::macro) {
                break;
            }

            form = evaluate_macro(syntax, evaluator, form, *id, trace);
            ++depth;
        }

        auto const count{syntax.children(form).size()};
        auto const start{output.size()};
        for (std::size_t i{}; i < count; ++i) {
            expand(syntax, evaluator, syntax.child(form, i), depth, trace, output);
        }

        auto const children{std::span{output}.subspan(start)};
        auto result{form};
        if (trace.value || !std::ranges::equal(children, syntax.children(form))) {
            auto closing{syntax.closing_span(form)};
            if (trace.value) {
                closing.expansion = trace;
            }
            result = syntax.add_list(syntax.token(form), children, closing);
        }
        output.resize(start);
        output.push_back(result);
    }
    std::size_t steps_{};
};
}

auto expand_expression(Syntax& syntax, Evaluator& evaluator, FormId form) -> FormId {
    return Expander{}.expression(syntax, evaluator, form);
}

auto expand_forms(Syntax& syntax, Evaluator& evaluator, HandleRange roots) -> HandleRange {
    return Expander{}.run(syntax, evaluator, roots);
}
}
