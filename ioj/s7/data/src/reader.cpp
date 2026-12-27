#include <ioj/s7/reader.h>

namespace ioj::s7 {
auto read_list(Ast const& ast, NodeIndex const node, std::string_view const path)
    -> ReadResult<std::span<NodeIndex const>> {
    if (ast.node(node).kind != NodeKind::List) {
        return read_error(AstErrorCode::InvalidType, path, "Expected a list");
    }
    return ast.children(node);
}
auto read_symbol(Ast const& ast, NodeIndex const node, std::string_view const path)
    -> ReadResult<std::string> {
    if (ast.node(node).kind != NodeKind::Symbol) {
        return read_error(AstErrorCode::InvalidType, path, "Expected a symbol");
    }
    std::string result{ast.text(node)};
    std::ranges::transform(result, result.begin(), ioj::tolower);
    return result;
}
auto read_number(Ast const& ast, NodeIndex const node, std::string_view const path)
    -> ReadResult<double> {
    switch (ast.node(node).kind) {
        case NodeKind::Integer:
            return static_cast<double>(ast.integer(node));
        case NodeKind::Real:
            return ast.real(node);
        case NodeKind::Ratio: {
            auto const ratio{ast.ratio(node)};
            if (ratio.denominator > 0) {
                return static_cast<double>(ratio.numerator) /
                       static_cast<double>(ratio.denominator);
            }
            return read_error(
                AstErrorCode::InvalidNumber, path, "Expected a positive ratio denominator");
        }
        default:
            return read_error(AstErrorCode::InvalidType, path, "Expected a real number");
    }
}
}
