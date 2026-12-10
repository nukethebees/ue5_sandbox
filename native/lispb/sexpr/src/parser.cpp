#include <codegen/sexpr/parser.h>

#include <codegen/schema/file_form.h>
#include <codegen/schema/semantic_form.h>
#include <codegen/schema/top_level_form.h>
#include <codegen/sexpr/evaluator.h>
#include <codegen/sexpr/sources.h>
#include <codegen/sexpr/syntax.h>
#include <lispb/diagnostics.h>
#include <lispb/strings.h>
#include <lispb/token_kind.h>

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <format>
#include <limits>
#include <string>
#include <system_error>

namespace lispb::codegen::sexpr {

static auto is_name(std::string_view const name) -> bool {
    return !name.empty() && std::islower(static_cast<unsigned char>(name.front())) != 0 &&
           std::ranges::all_of(name, [](unsigned char const character) {
               return std::isalnum(character) != 0 || character == '_' || character == '-';
           });
}

auto Parser::macro_definition(FormId form) const -> MacroDefinition {
    if (syntax_.children(form).size() != 4 ||
        syntax_.kind(syntax_.child(form, 1)) != TokenKind::atom ||
        !syntax_.is_list(syntax_.child(form, 2))) {
        fail(form, "expected (defmacro name (parameters...) expression)");
    }
    auto const spelling{syntax_.text(syntax_.child(form, 1))};
    if (!is_name(spelling) || try_parse_serialized_semantic_form(spelling) ||
        try_parse_serialized_top_level_form(spelling) || spelling == "include" ||
        try_parse_serialized_file_form(spelling) || spelling == "lispb-project") {
        fail(form, "macro name must start with a lowercase letter and not name a built-in form");
    }
    MacroDefinition result;
    auto parameters{syntax_.children(syntax_.child(form, 2))};
    for (std::size_t i{}; i < parameters.size(); ++i) {
        bool variadic{syntax_.text(parameters[i]) == "&rest"};
        if (variadic) {
            if (i + 2 != parameters.size()) {
                fail(form, "&rest requires one final parameter");
            }
            ++i;
        }
        auto parameter{parameters[i]};
        auto id{syntax_.identifier(parameter)};
        if (syntax_.kind(parameter) != TokenKind::atom || syntax_.text(parameter) == "&rest" ||
            std::ranges::contains(result.parameters, id)) {
            fail(parameter, "invalid or duplicate macro parameter");
        }
        if (variadic) {
            result.rest = id;
        } else {
            result.parameters.push_back(id);
        }
    }
    result.body = syntax_.child(form, 3);
    return result;
}

Parser::Parser(Syntax& syntax)
    : syntax_{syntax} {}
auto Parser::syntax() const -> Syntax& {
    return syntax_;
}
void Parser::fail(FormId form, std::string_view message) const {
    fail(syntax_.token_span(form), message);
}
void Parser::fail(SourceSpan span, std::string_view message) const {
    syntax_.sources().diagnostics().fail(syntax_.sources(), span, message);
}
auto Parser::text_id(FormId form, std::string_view purpose) const -> StringId {
    static_cast<void>(text(form, purpose));
    return syntax_.text_id(form);
}
auto Parser::identifier(FormId form, std::string_view purpose) const -> StringId {
    auto const value{text_id(form, purpose)};
    if (syntax_.kind(form) == TokenKind::string &&
        syntax_.text(form).starts_with("lispb_gensym_")) {
        fail(form, "lispb_gensym_ is reserved for generated symbols");
    }
    return syntax_.kind(form) == TokenKind::atom ? syntax_.identifier(form)
                                                 : syntax_.strings().intern(value);
}

auto Parser::text(FormId const form, std::string_view const purpose) const -> std::string_view {
    if (syntax_.is_list(form) ||
        (syntax_.kind(form) != TokenKind::atom && syntax_.kind(form) != TokenKind::string)) {
        fail(syntax_.token_span(form), std::format("{} must be text or a symbol", purpose));
    }
    return syntax_.text(form);
}

auto Parser::boolean(FormId const form, std::string_view const purpose) const -> bool {
    auto& evaluator{syntax_.evaluator()};
    auto const id{evaluator.evaluate(form)};
    if (evaluator.kind(id) != ValueKind::boolean) {
        fail(syntax_.span(form), std::format("{} must be 'true' or 'false'", purpose));
    }
    return evaluator.boolean(id);
}

auto Parser::integer(FormId const form, std::string_view const purpose) const -> int {
    auto& evaluator{syntax_.evaluator()};
    auto const n{evaluator.integer(form, purpose)};
    auto const max{static_cast<std::uint64_t>(std::numeric_limits<int>::max())};
    if (n.magnitude > max + static_cast<unsigned>(n.negative)) {
        fail(syntax_.span(form), std::format("{} is out of range", purpose));
    }
    return static_cast<int>(n.negative ? -static_cast<std::int64_t>(n.magnitude)
                                       : static_cast<std::int64_t>(n.magnitude));
}

auto Parser::number(FormId const form, std::string_view const purpose) const -> double {
    auto& evaluator{syntax_.evaluator()};
    auto const id{evaluator.evaluate(form)};
    if (!evaluator.is_floating(id)) {
        fail(syntax_.span(form),
             std::format("{} requires a float, got {}", purpose, evaluator.spelling(id)));
    }
    return evaluator.floating(id);
}

}
