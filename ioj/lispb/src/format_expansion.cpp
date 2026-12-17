#include <lispb/format_expansion.h>

#include <lispb/cpp_string.h>
#include <lispb/strings.h>
#include <lispb/syntax/forms.h>
#include <lispb/syntax/tokens.h>
#include <lispb/token_kind.h>

#include <cstddef>
#include <string>

namespace lispb {
namespace {

using lispb::FormId;
using lispb::HandleRange;
using lispb::TokenKind;

void format_form(Strings const& strings,
                 Tokens const& tokens,
                 Forms const& forms,
                 FormId const form,
                 std::size_t const indent,
                 std::string& output) {
    if (!forms.is_list(tokens, form)) {
        auto const token{forms.token(form)};
        auto const kind{tokens.kind(token)};
        if (kind == TokenKind::raw_literal) {
            output += '#';
            output += tokens.tag(strings, token);
            output += '{';
            output += tokens.text(strings, token);
            output += '}';
            output += tokens.tag(strings, token);
            output += '#';
        } else if (kind == TokenKind::attribute) {
            output += ':';
            output += tokens.text(strings, token);
        } else if (kind == TokenKind::string) {
            output += '"';
            output += lispb::cpp::escape_cpp_string(tokens.text(strings, token));
            output += '"';
        } else if (!tokens.text_id(token).value &&
                   (tokens.is_number(token) || kind == TokenKind::boolean)) {
            output += tokens.scalar_spelling(token);
        } else {
            output += tokens.text(strings, token);
        }

        return;
    }

    output += '(';
    auto const children{forms.children(form)};
    auto const count{children.size()};

    for (std::size_t index{}; index < count; ++index) {
        auto const child{children[index]};
        if (index != 0) {
            auto const previous{children[index - 1]};
            if (tokens.kind(forms.token(previous)) != TokenKind::attribute &&
                (forms.is_list(tokens, child) || forms.is_list(tokens, previous) ||
                 tokens.kind(forms.token(child)) == TokenKind::attribute)) {
                output += '\n';
                output.append(indent + 2, ' ');
            } else {
                output += ' ';
            }
        }

        format_form(strings, tokens, forms, child, indent + 2, output);
    }

    output += ')';
}

}

auto format_expansion(Strings const& strings,
                      Tokens const& tokens,
                      Forms const& forms,
                      HandleRange const roots) -> std::string {
    std::string result;

    for (auto const form : forms.items(roots)) {
        if (!result.empty()) {
            result += '\n';
        }

        format_form(strings, tokens, forms, form, 0, result);
        result += '\n';
    }

    return result;
}

}
