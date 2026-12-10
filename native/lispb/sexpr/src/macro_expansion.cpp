#include <codegen/schema/file_form.h>
#include <codegen/schema/semantic_form.h>
#include <codegen/schema/top_level_form.h>
#include <codegen/sexpr/parser.h>
#include <codegen/sexpr/reader.h>
#include <codegen/sexpr/source_error.h>
#include <codegen/sexpr/sources.h>
#include <codegen/sexpr/syntax.h>
#include <lispb/diagnostics.h>
#include <lispb/strings.h>

#include <algorithm>
#include <cctype>
#include <format>
#include <iterator>
#include <unordered_map>
#include <vector>

namespace lispb::codegen::sexpr {
namespace {
auto is_name(std::string_view const name) -> bool {
    return !name.empty() && std::islower(static_cast<unsigned char>(name.front())) != 0 &&
           std::ranges::all_of(name, [](unsigned char const character) {
               return std::isalnum(character) != 0 || character == '_' || character == '-';
           });
}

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
            auto kind{try_parse_serialized_file_form(syntax_.head(form))};
            if (kind == FileForm::macro || kind == FileForm::definition) {
                if (syntax_.children(form).size() != (kind == FileForm::definition ? 3u : 4u) ||
                    syntax_.kind(syntax_.child(form, 1)) != TokenKind::atom) {
                    parser_.fail(form, "invalid binding declaration");
                }
                auto name{syntax_.identifier(syntax_.child(form, 1))};
                auto file{syntax_.token_span(form).file};
                if (kind == FileForm::definition) {
                    values.push_back(
                        evaluator.bind(file, name, BindingKind::value, syntax_.child(form, 2)));
                } else {
                    evaluator.bind(file, name, BindingKind::macro, form);
                    define(form);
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
    void define(FormId form) {
        if (syntax_.children(form).size() != 4 ||
            syntax_.kind(syntax_.child(form, 1)) != TokenKind::atom ||
            !syntax_.is_list(syntax_.child(form, 2))) {
            parser_.fail(form, "expected (defmacro name (parameters...) expression)");
        }
        auto const spelling{syntax_.text(syntax_.child(form, 1))};
        if (!is_name(spelling) || try_parse_serialized_semantic_form(spelling) ||
            try_parse_serialized_top_level_form(spelling) || spelling == "include" ||
            try_parse_serialized_file_form(spelling) || spelling == "lispb-project") {
            parser_.fail(
                form, "macro name must start with a lowercase letter and not name a built-in form");
        }
        names_.emplace(form, bodies_.size());
        auto parameters{syntax_.children(syntax_.child(form, 2))};
        auto begin{parameter_names_.size()};
        StringId rest{};
        for (std::size_t i{}; i < parameters.size(); ++i) {
            bool variadic{syntax_.text(parameters[i]) == "&rest"};
            if (variadic) {
                if (i + 2 != parameters.size()) {
                    parser_.fail(form, "&rest requires one final parameter");
                }
                ++i;
            }
            auto parameter{parameters[i]};
            auto id{syntax_.identifier(parameter)};
            if (syntax_.kind(parameter) != TokenKind::atom || syntax_.text(parameter) == "&rest" ||
                std::ranges::contains(std::span{parameter_names_}.subspan(begin), id)) {
                parser_.fail(parameter, "invalid or duplicate macro parameter");
            }
            if (variadic) {
                rest = id;
            } else {
                parameter_names_.push_back(id);
            }
        }
        parameters_.push_back({static_cast<std::uint32_t>(begin),
                               static_cast<std::uint32_t>(parameter_names_.size() - begin)});
        rest_.push_back(rest);
        bodies_.push_back(syntax_.child(form, 3));
    }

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
        auto definition{evaluator.binding(id).form};
        if (!names_.contains(definition)) {
            define(definition);
        }
        auto index{names_.at(definition)};
        auto parameters{parameters_[index]};
        if (count <= parameters.count || (!rest_[index].value && count != parameters.count + 1)) {
            parser_.fail(form,
                         std::format("macro '{}' expects {} arguments", head, parameters.count));
        }
        std::vector<Binding> bindings;
        for (std::uint32_t i{}; i < parameters.count; ++i) {
            bindings.push_back({parameter_names_[parameters.offset + i],
                                evaluator.syntax_value(syntax_.child(form, i + 1))});
        }
        if (rest_[index].value) {
            auto tail{syntax_.children(form).subspan(parameters.count + 1)};
            std::vector<FormId> arguments{tail.begin(), tail.end()};
            auto list{syntax_.add_list(syntax_.token(form), arguments, syntax_.closing_span(form))};
            bindings.push_back({rest_[index], evaluator.syntax_value(list)});
        }
        auto invocation{syntax_.token_span(form)};
        if (expansion.value) {
            invocation.expansion = expansion;
        }
        auto body{bodies_[index]};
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
            auto head{syntax_.head(form)};
            if (!syntax_.is_list(form)) {
                output.push_back(trace.value ? syntax_.add_leaf(syntax_.token(form), trace) : form);
                return;
            }
            if (head == "quote" || head == "quasiquote" || head == "for/list") {
                output.push_back(traced_syntax(form, trace));
                return;
            }
            if (head == "unquote" || head == "unquote-splicing") {
                parser_.fail(form, "unquote outside quasiquote");
            }
            if (try_parse_serialized_file_form(head) || head == "include") {
                parser_.fail(form,
                             "unexpected binding form; define, defmacro, import and export are "
                             "top-level source declarations");
            }
            auto count{syntax_.children(form).size()};
            if (head == "splice") {
                for (std::size_t i{1}; i < count; ++i) {
                    expand(syntax_.child(form, i), depth, trace, output);
                }
                return;
            }
            auto name{head.empty() ? StringId{} : syntax_.identifier(syntax_.child(form, 0))};
            auto& evaluator{syntax_.evaluator()};
            auto id{head.empty()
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
    std::unordered_map<FormId, std::size_t> names_;
    std::vector<FormId> bodies_;
    std::vector<HandleRange> parameters_;
    std::vector<StringId> parameter_names_;
    std::vector<StringId> rest_;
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
