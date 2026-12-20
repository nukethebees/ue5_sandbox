#include <lispb/format_expansion.h>

#include <lispb/cpp_string.h>
#include <lispb/form_id.h>
#include <lispb/forms.h>
#include <lispb/signed_magnitude.h>
#include <lispb/strings.h>
#include <lispb/syntax_indices.h>
#include <lispb/tokens.h>

#include <cstddef>
#include <string>
#include <utility>

namespace lispb {
namespace {

auto scalar_spelling(Tokens const& tokens, TokenId token, FormKind kind) -> std::string {
    switch (kind) {
        case FormKind::Integer:
            return to_string(tokens.literal_integer(token));
        case FormKind::Boolean:
            return tokens.payload(token) ? "true" : "false";
        case FormKind::Float32:
            return format_float_literal(tokens.literal_float32(token));
        case FormKind::Float64:
            return format_float_literal(tokens.literal_float64(token));
        default:
            std::unreachable();
    }
}

void format_form(Strings const& strings,
                 Tokens const& tokens,
                 Forms const& forms,
                 FormId const form,
                 std::size_t const indent,
                 std::string& output) {
    if (!Forms::is_list(form)) {
        auto const token{forms.token(form)};
        auto const kind{form.kind()};
        if (kind == FormKind::RawLiteral) {
            output += '#';
            output += tokens.tag(strings, token);
            output += '{';
            output += tokens.text(strings, token);
            output += '}';
            output += tokens.tag(strings, token);
            output += '#';
        } else if (kind == FormKind::String) {
            output += '"';
            output += lispb::cpp::escape_cpp_string(tokens.text(strings, token));
            output += '"';
        } else if (kind == FormKind::Symbol || tokens.text_id(token).value) {
            output += tokens.text(strings, token);
        } else {
            output += scalar_spelling(tokens, token, kind);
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
            if (Forms::is_list(child) || Forms::is_list(previous)) {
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
                      FormSpan const root_form_span) -> std::string {
    std::string result;

    for (auto const form : forms.ids(root_form_span)) {
        if (!result.empty()) {
            result += '\n';
        }

        format_form(strings, tokens, forms, form, 0, result);
        result += '\n';
    }

    return result;
}

}
