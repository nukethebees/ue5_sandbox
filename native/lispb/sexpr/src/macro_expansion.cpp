#include <codegen/sexpr/parser.h>
#include <codegen/sexpr/reader.h>
#include <codegen/sexpr/source_error.h>
#include <codegen/sexpr/sources.h>
#include <codegen/sexpr/syntax.h>
#include <lispb/diagnostics.h>
#include <lispb/strings.h>

#include <algorithm>
#include <format>
#include <iterator>
#include <vector>

namespace lispb::codegen::sexpr {
namespace {
class Expander {
  public:
    explicit Expander(Syntax& syntax)
        : syntax_{syntax}
        , parser_{syntax} {}

    auto expression(FormId form) -> FormId {
        std::vector<FormId> output;
        expand(form, 0, {}, output);
        if (output.size() != 1) {
            parser_.fail(form, "expected exactly one expanded expression");
        }
        return output.front();
    }

    auto run(HandleRange roots) -> HandleRange {
        std::vector<FormId> output;
        std::vector<BindingId> values;
        auto& evaluator{syntax_.evaluator()};
        for (auto form : syntax_.forms(roots)) {
            auto kind{syntax_.head_keyword(form)};
            if (kind == LanguageKeyword::macro || kind == LanguageKeyword::definition) {
                if (syntax_.children(form).size() !=
                        (kind == LanguageKeyword::definition ? 3u : 4u) ||
                    !syntax_.is_bare(syntax_.child(form, 1))) {
                    parser_.fail(form, "invalid binding declaration");
                }
                auto name{syntax_.identifier(syntax_.child(form, 1))};
                auto file{syntax_.token_span(form).file};
                if (kind == LanguageKeyword::definition) {
                    values.push_back(
                        evaluator.bind(file, name, BindingKind::value, syntax_.child(form, 2)));
                } else {
                    evaluator.bind_macro(file, name, form, parser_.macro_definition(form));
                }
            } else {
                output.push_back(form);
            }
        }
        for (auto id : values) {
            evaluator.resolve(id);
        }
        std::vector<FormId> expanded;
        for (auto form : output) {
            expand(form, 0, {}, expanded);
        }
        return syntax_.range(expanded);
    }
  private:
    auto traced_syntax(FormId form, ExpansionId trace) -> FormId {
        if (!trace.value) {
            return form;
        }
        if (!syntax_.is_list(form)) {
            return syntax_.add_leaf(syntax_.token(form), trace);
        }

        auto const count{syntax_.children(form).size()};
        std::vector<FormId> children;
        children.reserve(count);
        for (std::size_t i{}; i < count; ++i) {
            children.push_back(traced_syntax(syntax_.child(form, i), trace));
        }
        auto closing{syntax_.closing_span(form)};
        closing.expansion = trace;
        return syntax_.add_list(syntax_.token(form), children, closing);
    }

    auto evaluate_macro(FormId form, BindingId id, ExpansionId& expansion) -> FormId {
        auto& evaluator{syntax_.evaluator()};
        auto const count{syntax_.children(form).size()};
        auto const head{syntax_.head(form)};
        auto const name{syntax_.identifier(syntax_.child(form, 0))};
        auto const& definition{evaluator.macro(id)};
        auto const parameter_count{definition.parameters.size()};
        if (count <= parameter_count || (!definition.rest.value && count != parameter_count + 1)) {
            parser_.fail(form,
                         std::format("macro '{}' expects {} arguments", head, parameter_count));
        }
        std::vector<Binding> bindings;
        for (std::uint32_t i{}; i < parameter_count; ++i) {
            bindings.push_back(
                {definition.parameters[i], evaluator.syntax_value(syntax_.child(form, i + 1))});
        }
        if (definition.rest.value) {
            auto tail{syntax_.children(form).subspan(parameter_count + 1)};
            std::vector<FormId> arguments{tail.begin(), tail.end()};
            auto list{syntax_.add_list(syntax_.token(form), arguments, syntax_.closing_span(form))};
            bindings.push_back({definition.rest, evaluator.syntax_value(list)});
        }
        auto invocation{syntax_.token_span(form)};
        if (expansion.value) {
            invocation.expansion = expansion;
        }
        auto body{definition.body};
        expansion = syntax_.sources().add_expansion(name, invocation, syntax_.token_span(body));
        auto const value{evaluator.evaluate(body, {bindings})};
        if (evaluator.kind(value) != ValueKind::syntax) {
            parser_.fail(body, "macro must return syntax");
        }
        return evaluator.quoted(value);
    }

    void expand(FormId form, unsigned depth, ExpansionId trace, std::vector<FormId>& output) {
        try {
            expand_into(form, depth, trace, output);
        } catch (SourceError const& error) {
            auto& diagnostics{syntax_.sources().diagnostics()};
            if (!trace.value || diagnostics.span(error.diagnostic()).expansion.value) {
                throw;
            }

            diagnostics.set_expansion(error.diagnostic(), trace);
            throw SourceError{diagnostics, syntax_.sources(), error.diagnostic()};
        }
    }

    void expand_into(FormId form, unsigned depth, ExpansionId& trace, std::vector<FormId>& output) {
        while (true) {
            if ((trace.value && ++steps_ > 100000) || depth > 128) {
                parser_.fail(form, "recursive macro expansion or expansion limit exceeded");
            }
            auto head{syntax_.head_keyword(form)};
            if (!syntax_.is_list(form)) {
                output.push_back(trace.value ? syntax_.add_leaf(syntax_.token(form), trace) : form);
                return;
            }
            if (head == LanguageKeyword::quote || head == LanguageKeyword::quasiquote ||
                head == LanguageKeyword::for_list) {
                output.push_back(traced_syntax(form, trace));
                return;
            }
            if (head == LanguageKeyword::unquote || head == LanguageKeyword::unquote_splicing) {
                parser_.fail(form, "unquote outside quasiquote");
            }
            if ((head && is_file_form(*head)) || head == LanguageKeyword::include) {
                parser_.fail(form,
                             "unexpected binding form; define, defmacro, import and export are "
                             "top-level source declarations");
            }
            auto count{syntax_.children(form).size()};
            if (head == LanguageKeyword::splice) {
                for (std::size_t i{1}; i < count; ++i) {
                    expand(syntax_.child(form, i), depth, trace, output);
                }
                return;
            }
            auto name{syntax_.head(form).empty() ? StringId{}
                                                 : syntax_.identifier(syntax_.child(form, 0))};
            auto& evaluator{syntax_.evaluator()};
            auto id{syntax_.head(form).empty()
                        ? std::optional<BindingId>{}
                        : evaluator.lookup(syntax_.token_span(syntax_.child(form, 0)).file, name)};
            if (!id || evaluator.binding(*id).kind != BindingKind::macro) {
                break;
            }

            form = evaluate_macro(form, *id, trace);
            ++depth;
        }

        auto const count{syntax_.children(form).size()};
        auto const start{output.size()};
        for (std::size_t i{}; i < count; ++i) {
            expand(syntax_.child(form, i), depth, trace, output);
        }

        auto const children{std::span{output}.subspan(start)};
        auto result{form};
        if (trace.value || !std::ranges::equal(children, syntax_.children(form))) {
            auto closing{syntax_.closing_span(form)};
            if (trace.value) {
                closing.expansion = trace;
            }
            result = syntax_.add_list(syntax_.token(form), children, closing);
        }
        output.resize(start);
        output.push_back(result);
    }
    Syntax& syntax_;
    Parser parser_;
    std::size_t steps_{};
};
}

auto expand_expression(Syntax& syntax, FormId form) -> FormId {
    return Expander{syntax}.expression(form);
}

auto expand_forms(Syntax& syntax, HandleRange roots) -> HandleRange {
    return Expander{syntax}.run(roots);
}
}
