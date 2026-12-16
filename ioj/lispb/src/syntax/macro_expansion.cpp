#include <lispb/diagnostics.h>
#include <lispb/strings.h>
#include <lispb/syntax/evaluator.h>
#include <lispb/syntax/forms.h>
#include <lispb/syntax/reader.h>
#include <lispb/syntax/source_error.h>
#include <lispb/syntax/sources.h>
#include <lispb/syntax/tokens.h>

#include <algorithm>
#include <format>
#include <iterator>
#include <vector>

namespace lispb {
namespace {
auto macro_definition(Sources const& sources, Tokens const& tokens, Forms const& forms, FormId form)
    -> MacroDefinition {
    if (forms.children(form).size() != 4 || !forms.is_bare(tokens, forms.child(form, 1)) ||
        !forms.is_list(tokens, forms.child(form, 2))) {
        forms.fail(sources, tokens, form, "expected (defmacro name (parameters...) expression)");
    }
    if (!tokens.spelling(forms.token(forms.child(form, 1))).macro_name()) {
        forms.fail(sources,
                   tokens,
                   form,
                   "macro name must start with a lowercase letter and not name a built-in form");
    }
    MacroDefinition result;
    auto parameters{forms.children(forms.child(form, 2))};
    for (std::size_t i{}; i < parameters.size(); ++i) {
        bool variadic{tokens.keyword(forms.token(parameters[i])) == LanguageKeyword::rest};
        if (variadic) {
            if (i + 2 != parameters.size()) {
                forms.fail(sources, tokens, form, "&rest requires one final parameter");
            }
            ++i;
        }
        auto parameter{parameters[i]};
        auto id{tokens.identifier(forms.token(parameter))};
        if (!forms.is_bare(tokens, parameter) ||
            tokens.keyword(forms.token(parameter)) == LanguageKeyword::rest ||
            std::ranges::contains(result.parameters, id)) {
            forms.fail(sources, tokens, parameter, "invalid or duplicate macro parameter");
        }
        if (variadic) {
            result.rest = id;
        } else {
            result.parameters.push_back(id);
        }
    }
    result.body = forms.child(form, 3);
    return result;
}

class Expander {
  public:
    auto expression(Sources& sources,
                    Tokens& tokens,
                    Forms& forms,
                    Evaluator& evaluator,
                    FormId form) -> FormId {
        std::vector<FormId> output;
        expand(sources, tokens, forms, evaluator, form, 0, {}, output);
        if (output.size() != 1) {
            forms.fail(sources, tokens, form, "expected exactly one expanded expression");
        }
        return output.front();
    }

    auto
        run(Sources& sources, Tokens& tokens, Forms& forms, Evaluator& evaluator, HandleRange roots)
            -> HandleRange {
        std::vector<FormId> output;
        std::vector<BindingId> values;
        for (auto form : forms.items(roots)) {
            auto kind{forms.head_keyword(tokens, form)};
            if (kind == LanguageKeyword::macro || kind == LanguageKeyword::definition) {
                if (forms.children(form).size() !=
                        (kind == LanguageKeyword::definition ? 3u : 4u) ||
                    !forms.is_bare(tokens, forms.child(form, 1))) {
                    forms.fail(sources, tokens, form, "invalid binding declaration");
                }
                auto name{tokens.identifier(forms.token(forms.child(form, 1)))};
                auto file{forms.token_span(tokens, form).file};
                if (kind == LanguageKeyword::definition) {
                    values.push_back(evaluator.bind(sources,
                                                    tokens,
                                                    forms,
                                                    file,
                                                    name,
                                                    BindingKind::value,
                                                    forms.child(form, 2)));
                } else {
                    evaluator.bind_macro(sources,
                                         tokens,
                                         forms,
                                         file,
                                         name,
                                         form,
                                         macro_definition(sources, tokens, forms, form));
                }
            } else {
                output.push_back(form);
            }
        }
        for (auto id : values) {
            evaluator.resolve(sources, tokens, forms, id);
        }
        std::vector<FormId> expanded;
        for (auto form : output) {
            expand(sources, tokens, forms, evaluator, form, 0, {}, expanded);
        }
        return forms.range(expanded);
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

    auto evaluate_macro(Sources& sources,
                        Tokens& tokens,
                        Forms& forms,
                        Evaluator& evaluator,
                        FormId form,
                        BindingId id,
                        ExpansionId& expansion) -> FormId {
        auto const count{forms.children(form).size()};
        auto const head{forms.head(sources.strings(), tokens, form)};
        auto const name{tokens.identifier(forms.token(forms.child(form, 0)))};
        auto const& definition{evaluator.macro(id)};
        auto const parameter_count{definition.parameters.size()};
        if (count <= parameter_count || (!definition.rest.value && count != parameter_count + 1)) {
            forms.fail(sources,
                       tokens,
                       form,
                       std::format("macro '{}' expects {} arguments", head, parameter_count));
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
        auto const value{evaluator.evaluate(sources, tokens, forms, body, {bindings})};
        if (value.kind() != ValueKind::syntax) {
            forms.fail(sources, tokens, body, "macro must return syntax");
        }
        return evaluator.quoted(value);
    }

    void expand(Sources& sources,
                Tokens& tokens,
                Forms& forms,
                Evaluator& evaluator,
                FormId form,
                unsigned depth,
                ExpansionId trace,
                std::vector<FormId>& output) {
        try {
            expand_into(sources, tokens, forms, evaluator, form, depth, trace, output);
        } catch (SourceError const& error) {
            auto& diagnostics{sources.diagnostics()};
            if (!trace.value || diagnostics.span(error.diagnostic()).expansion.value) {
                throw;
            }

            diagnostics.set_expansion(error.diagnostic(), trace);
            throw SourceError{diagnostics, sources, error.diagnostic()};
        }
    }

    void expand_into(Sources& sources,
                     Tokens& tokens,
                     Forms& forms,
                     Evaluator& evaluator,
                     FormId form,
                     unsigned depth,
                     ExpansionId& trace,
                     std::vector<FormId>& output) {
        while (true) {
            if ((trace.value && ++steps_ > 100000) || depth > 128) {
                forms.fail(
                    sources, tokens, form, "recursive macro expansion or expansion limit exceeded");
            }
            auto head{forms.head_keyword(tokens, form)};
            if (!forms.is_list(tokens, form)) {
                output.push_back(trace.value ? forms.add_leaf(tokens, forms.token(form), trace)
                                             : form);
                return;
            }
            if (head == LanguageKeyword::quote || head == LanguageKeyword::quasiquote ||
                head == LanguageKeyword::for_list) {
                output.push_back(traced_syntax(tokens, forms, form, trace));
                return;
            }
            if (head == LanguageKeyword::unquote || head == LanguageKeyword::unquote_splicing) {
                forms.fail(sources, tokens, form, "unquote outside quasiquote");
            }
            if ((head && is_file_form(*head)) || head == LanguageKeyword::include) {
                forms.fail(sources,
                           tokens,
                           form,
                           "unexpected binding form; define, defmacro, import and export are "
                           "top-level source declarations");
            }
            auto count{forms.children(form).size()};
            if (head == LanguageKeyword::splice) {
                for (std::size_t i{1}; i < count; ++i) {
                    expand(sources,
                           tokens,
                           forms,
                           evaluator,
                           forms.child(form, i),
                           depth,
                           trace,
                           output);
                }
                return;
            }
            auto const name{forms.head_symbol(tokens, form)};
            if (!name.value) {
                break;
            }
            auto id{evaluator.lookup(forms.token_span(tokens, forms.child(form, 0)).file, name)};
            if (!id || evaluator.binding(*id).kind != BindingKind::macro) {
                break;
            }

            form = evaluate_macro(sources, tokens, forms, evaluator, form, *id, trace);
            ++depth;
        }

        auto const count{forms.children(form).size()};
        auto const start{output.size()};
        for (std::size_t i{}; i < count; ++i) {
            expand(sources, tokens, forms, evaluator, forms.child(form, i), depth, trace, output);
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
    }
    std::size_t steps_{};
};
}

auto expand_expression(
    Sources& sources, Tokens& tokens, Forms& forms, Evaluator& evaluator, FormId form) -> FormId {
    return Expander{}.expression(sources, tokens, forms, evaluator, form);
}

auto expand_forms(Sources& sources,
                  Tokens& tokens,
                  Forms& forms,
                  Evaluator& evaluator,
                  HandleRange roots) -> HandleRange {
    return Expander{}.run(sources, tokens, forms, evaluator, roots);
}
}
