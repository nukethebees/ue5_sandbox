#include <ioj/s7/ast.h>

#include <ioj/is_any.h>
#include <ioj/require.h>
#include <ioj/virtual_array.h>

namespace ioj::s7 {
namespace {
void require_range(Node const& node, std::size_t const size) {
    require(node.offset <= size, "Invalid AST node");
    require(node.count <= size - node.offset, "Invalid AST node");
}
template <typename T>
auto scalar(Node const& node, NodeKind const kind, VirtualArray<T> const& storage) -> T {
    require(node.kind == kind, "Invalid AST node");
    require(node.count == 1, "Invalid AST node");
    require_range(node, storage.size());
    return storage[node.offset];
}
}

auto Ast::node(NodeIndex const index) const -> Node const& {
    require(index < nodes.size(), "Invalid AST node");
    return nodes[index];
}
auto Ast::children(NodeIndex const index) const -> std::span<NodeIndex const> {
    auto const& value{node(index)};
    require(value.kind == NodeKind::List || value.kind == NodeKind::Vector, "Invalid AST node");
    require_range(value, child_indices.size());
    return std::span<NodeIndex const>{child_indices}.subspan(value.offset, value.count);
}
auto Ast::text(NodeIndex const index) const -> std::string_view {
    auto const& value{node(index)};
    require(ioj::is_any(value.kind, {NodeKind::Symbol, NodeKind::Keyword, NodeKind::String}),
            "Invalid AST node");
    require_range(value, text_bytes.size());
    return std::string_view{text_bytes}.substr(value.offset, value.count);
}
auto Ast::boolean(NodeIndex const index) const -> bool {
    return scalar(node(index), NodeKind::Boolean, booleans) != 0;
}
auto Ast::integer(NodeIndex const index) const -> std::int64_t {
    return scalar(node(index), NodeKind::Integer, integers);
}
auto Ast::ratio(NodeIndex const index) const -> Ratio {
    return scalar(node(index), NodeKind::Ratio, ratios);
}
auto Ast::real(NodeIndex const index) const -> double {
    return scalar(node(index), NodeKind::Real, reals);
}
}
