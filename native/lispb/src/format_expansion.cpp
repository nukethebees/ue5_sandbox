#include <lispb/format_expansion.h>

#include <lispb/cpp_string.h>
#include <lispb/syntax/syntax.h>

#include <cstddef>
#include <string>

namespace lispb {
namespace {

using lispb::FormId;
using lispb::HandleRange;
using lispb::Syntax;
using lispb::TokenKind;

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
        } else if (syntax.kind(token) == TokenKind::attribute) {
            output += ':';
            output += syntax.text(token);
        } else if (syntax.kind(token) == TokenKind::string) {
            output += '"';
            output += lispb::cpp::escape_cpp_string(syntax.text(token));
            output += '"';
        } else if (!syntax.text_id(token).value &&
                   (syntax.is_number(form) || syntax.kind(token) == TokenKind::boolean)) {
            output += syntax.scalar_spelling(form);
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
            if (syntax.kind(previous) != TokenKind::attribute &&
                (syntax.is_list(child) || syntax.is_list(previous) ||
                 syntax.kind(child) == TokenKind::attribute)) {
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
