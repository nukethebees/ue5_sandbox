#include <lispb/sexpr_renderer.h>

#include <ioj/index_span.h>

#include <lispb/sexpr_ir.h>

#include <utility>

namespace lispb {

auto SExprRenderer::render(ioj::StringStorage& output, Expr value) const -> std::string_view {
    auto const first{output.size()};
    append(output, value, 0);
    return output.view(ioj::IndexSpan::from_half_open(first, output.size()));
}

void SExprRenderer::append_string(ioj::StringStorage& output, std::string_view value) const {
    output += '"';

    for (auto const character : value) {
        switch (character) {
            case '\\':
                output += "\\\\";
                break;
            case '"':
                output += "\\\"";
                break;
            case '\n':
                output += "\\n";
                break;
            case '\r':
                output += "\\r";
                break;
            case '\t':
                output += "\\t";
                break;
            default:
                if (static_cast<unsigned char>(character) < 32) {
                    constexpr std::string_view hex{"0123456789abcdef"};
                    auto const byte{static_cast<unsigned char>(character)};
                    output += "\\x";
                    output += hex[byte >> 4];
                    output += hex[byte & 15];
                    output += ';';
                } else {
                    output += character;
                }
                break;
        }
    }

    output += '"';
}

void SExprRenderer::append_values(ioj::StringStorage& output,
                                  std::span<Expr const> values,
                                  std::size_t depth) const {
    bool first{true};

    for (auto const value : values) {
        if (!first) {
            output += ' ';
        }

        append(output, value, depth);
        first = false;
    }
}

void SExprRenderer::append(ioj::StringStorage& output, Expr value, std::size_t depth) const {
    switch (value.kind()) {
        case SExprKind::atom:
            output += ir_.text(value.index());
            break;
        case SExprKind::string:
            append_string(output, ir_.text(value.index()));
            break;
        case SExprKind::quote:
            output += '\'';
            append(output, ir_.quotes_[value.index()], depth);
            break;
        case SExprKind::list: {
            auto const index{value.index()};
            auto const range{ir_.list_rows_[index]};
            auto const rows{std::span{ir_.rows_}.subspan(range.offset, range.count)};

            output += '(';
            append_values(output, ir_.children(ir_.list_headers_[index]), depth);

            for (auto const row : rows) {
                output += '\n';
                for (std::size_t indent{}; indent <= depth; ++indent) {
                    output += "  ";
                }
                append_values(output, ir_.children(row), depth + 1);
            }

            output += ')';
            break;
        }
        case SExprKind::invalid:
            std::unreachable();
    }
}
}
