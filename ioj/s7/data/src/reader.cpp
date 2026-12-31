#include <ioj/s7/reader.h>

#include <ioj/require.h>

#include <utility>

namespace ioj::s7 {
auto read_list(Ast const& ast, NodeIndex const node) -> std::span<NodeIndex const> {
    require(ast.node(node).kind == NodeKind::List, "Expected a list");
    return ast.children(node);
}
auto read_symbol(Ast const& ast, NodeIndex const node) -> std::string {
    require(ast.node(node).kind == NodeKind::Symbol, "Expected a symbol");
    std::string result{ast.text(node)};
    std::ranges::transform(result, result.begin(), ioj::tolower);
    return result;
}
auto read_number(Ast const& ast, NodeIndex const node) -> double {
    switch (ast.node(node).kind) {
        case NodeKind::Integer:
            return static_cast<double>(ast.integer(node));
        case NodeKind::Real:
            return ast.real(node);
        case NodeKind::Ratio: {
            auto const ratio{ast.ratio(node)};
            require(ratio.denominator > 0, "Expected a positive ratio denominator");
            return static_cast<double>(ratio.numerator) / static_cast<double>(ratio.denominator);
        }
        default:
            require(false, "Expected a real number");
            std::unreachable();
    }
}
}
