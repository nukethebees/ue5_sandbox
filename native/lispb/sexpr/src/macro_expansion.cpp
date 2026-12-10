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

    auto run(HandleRange roots) -> HandleRange {
        std::vector<FormId> output;
        for (auto form : syntax_.forms(roots)) {
            if (syntax_.head(form) == "defmacro") {
                define(form);
            } else {
                output.push_back(form);
            }
        }
        for (auto& form : output) {
            if (syntax_.head(form) != "include") {
                form = expand(form, 0, {});
            }
        }
        return syntax_.range(output);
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
            spelling == "defmacro" || spelling == "lispb-project") {
            parser_.fail(
                form, "macro name must start with a lowercase letter and not name a built-in form");
        }
        auto name{syntax_.identifier(syntax_.child(form, 1))};
        if (!names_.emplace(name, bodies_.size()).second) {
            parser_.fail(form, "duplicate macro");
        }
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

    auto expand(FormId form, unsigned depth, ExpansionId trace) -> FormId {
        if ((trace.value && ++steps_ > 100000) || depth > 128) {
            parser_.fail(form, "recursive macro expansion or expansion limit exceeded");
        }
        auto head{syntax_.head(form)};
        if (!syntax_.is_list(form)) {
            return trace.value ? syntax_.add_leaf(syntax_.token(form), trace) : form;
        }
        if (head == "quote" || head == "quasiquote") {
            return form;
        }
        if (head == "unquote" || head == "unquote-splicing") {
            parser_.fail(form, "unquote outside quasiquote");
        }
        if (head == "defmacro" || head == "include") {
            parser_.fail(form, "include and defmacro must be top-level source declarations");
        }
        auto count{syntax_.children(form).size()};
        auto name{head.empty() ? StringId{} : syntax_.identifier(syntax_.child(form, 0))};
        if (auto found{names_.find(name)}; found != names_.end()) {
            auto index{found->second};
            auto parameters{parameters_[index]};
            if (count <= parameters.count ||
                (!rest_[index].value && count != parameters.count + 1)) {
                parser_.fail(
                    form, std::format("macro '{}' expects {} arguments", head, parameters.count));
            }
            auto& evaluator{syntax_.evaluator()};
            std::vector<Binding> bindings;
            for (std::uint32_t i{}; i < parameters.count; ++i) {
                bindings.push_back({parameter_names_[parameters.offset + i],
                                    evaluator.syntax_value(syntax_.child(form, i + 1))});
            }
            if (rest_[index].value) {
                auto tail{syntax_.children(form).subspan(parameters.count + 1)};
                std::vector<FormId> arguments{tail.begin(), tail.end()};
                auto list{
                    syntax_.add_list(syntax_.token(form), arguments, syntax_.closing_span(form))};
                bindings.push_back({rest_[index], evaluator.syntax_value(list)});
            }
            auto invocation{syntax_.token_span(form)};
            if (trace.value) {
                invocation.expansion = trace;
            }
            auto body{bodies_[index]};
            auto expansion{
                syntax_.sources().add_expansion(name, invocation, syntax_.token_span(body))};
            ValueId value{};
            try {
                value = evaluator.evaluate(body, {bindings});
                if (evaluator.kind(value) != ValueKind::syntax) {
                    parser_.fail(body, "macro must return syntax");
                }
            } catch (SourceError const& error) {
                auto& diagnostics{syntax_.sources().diagnostics()};
                diagnostics.set_expansion(error.diagnostic(), expansion);
                throw SourceError{diagnostics, syntax_.sources(), error.diagnostic()};
            }
            return expand(evaluator.quoted(value), depth + 1, expansion);
        }
        std::vector<FormId> children;
        bool changed{trace.value != 0};
        for (std::size_t i{}; i < count; ++i) {
            auto child{syntax_.child(form, i)};
            auto result{expand(child, depth, trace)};
            if (!changed && result != child) {
                children.reserve(count);
                children.append_range(syntax_.children(form).first(i));
                changed = true;
            }
            if (changed) {
                children.push_back(result);
            }
        }
        if (!changed) {
            return form;
        }
        auto closing{syntax_.closing_span(form)};
        closing.expansion = trace;
        return syntax_.add_list(syntax_.token(form), children, closing);
    }
    Syntax& syntax_;
    Parser parser_;
    std::unordered_map<StringId, std::size_t> names_;
    std::vector<FormId> bodies_;
    std::vector<HandleRange> parameters_;
    std::vector<StringId> parameter_names_;
    std::vector<StringId> rest_;
    std::size_t steps_{};
};
}

auto expand_forms(Syntax& syntax, HandleRange roots) -> HandleRange {
    return Expander{syntax}.run(roots);
}
}
