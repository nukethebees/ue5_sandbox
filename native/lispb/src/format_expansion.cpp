#include <codegen/format_expansion.h>

#include <codegen/cpp_string.h>
#include <codegen/sexpr/syntax.h>

#include <cstddef>
#include <string>

namespace lispb::codegen {
namespace {

using lispb::codegen::sexpr::FormId;
using lispb::codegen::sexpr::HandleRange;
using lispb::codegen::sexpr::Syntax;
using lispb::codegen::sexpr::TokenKind;

void format_form(Syntax const& syntax,
                 FormId const form,
                 std::size_t const indent,
                 std::string& output) {
    if (!syntax.is_list(form)) {
        auto const token{syntax.token(form)};
        if (syntax.kind(token) == TokenKind::raw_literal) {
            output += '#';
            output += syntax.tag(token);
            output += '{';
            output += syntax.text(token);
            output += '}';
            output += syntax.tag(token);
            output += '#';
        } else if (syntax.kind(token) == TokenKind::keyword) {
            output += ':';
            output += syntax.text(token);
        } else if (syntax.kind(token) == TokenKind::string) {
            output += '"';
            output += lispb::codegen::escape_cpp_string(syntax.text(token));
            output += '"';
        } else if (auto const id{syntax.evaluator().embedded_value(form)}) {
            output += syntax.evaluator().spelling(*id);
        } else {
            output += syntax.text(token);
        }
        return;
    }
    output += '(';
    auto const count{syntax.children(form).size()};
    for (std::size_t index{}; index < count; ++index) {
        auto const child{syntax.children(form)[index]};
        if (index != 0) {
            auto const previous{syntax.children(form)[index - 1]};
            if (syntax.kind(previous) != TokenKind::keyword &&
                (syntax.is_list(child) || syntax.is_list(previous) ||
                 syntax.kind(child) == TokenKind::keyword)) {
                output += '\n';
                output.append(indent + 2, ' ');
            } else {
                output += ' ';
            }
        }
        format_form(syntax, child, indent + 2, output);
    }
    output += ')';
}

}

auto format_expansion(Syntax const& syntax, HandleRange const forms) -> std::string {
    std::string result;
    for (auto const form : syntax.forms(forms)) {
        if (!result.empty()) {
            result += '\n';
        }
        format_form(syntax, form, 0, result);
        result += '\n';
    }
    return result;
}

}
