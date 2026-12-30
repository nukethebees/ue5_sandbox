#include "ast_materialization.h"

#include <ioj/constrained_numbers.h>
#include <ioj/expected.h>
#include <ioj/frame_array.h>
#include <ioj/virtual_array.h>

#include <s7.h>

#include <algorithm>
#include <format>
#include <unordered_set>
#include <utility>

namespace ioj::s7::detail {
namespace {
auto make_ast(AstLimits const limits) -> Ast {
    auto const nodes{Positive<std::uint32_t>::make(std::max(1U, limits.max_nodes))};
    auto const edges{Positive<std::uint32_t>::make(std::max(1U, limits.max_child_indices))};
    return {.nodes = VirtualArray<Node>{nodes},
            .child_indices = VirtualArray<NodeIndex>{edges},
            .booleans = VirtualArray<std::uint8_t>{nodes},
            .integers = VirtualArray<std::int64_t>{nodes},
            .ratios = VirtualArray<Ratio>{nodes},
            .reals = VirtualArray<double>{nodes}};
}

// Copy evaluated Scheme data into owned flat storage. Track active pairs to reject
// cycles, and enforce limits before growing the AST; retain no interpreter handles.
class Materializer {
    using NodeResult = std::expected<NodeIndex, AstErrorCode>;

  public:
    Materializer(s7_scheme& scheme, AstLimits const limits)
        : scheme_{scheme}
        , limits_{limits}
        , ast_{make_ast(limits)} {}

    auto run(s7_pointer const value) -> AstResult {
        auto const root{copy(value, 0, "$")};
        if (!root) {
            return ioj::err<AstResult>(std::move(errors_));
        }
        ast_.root = *root;
        return ioj::ok<AstResult>(std::move(ast_));
    }
  private:
    auto fail(AstErrorCode const code, std::string const& path, std::string message) -> NodeResult {
        errors_.push_back({code, path, std::move(message)});
        return ioj::err<NodeResult>(code);
    }

    auto copy(s7_pointer const value, std::uint32_t const depth, std::string const& path)
        -> NodeResult {
        if (depth > limits_.max_depth) {
            return fail(
                AstErrorCode::LimitExceeded,
                path,
                std::format("AST nesting depth limit exceeded (maximum {})", limits_.max_depth));
        }
        if (ast_.nodes.size() >= limits_.max_nodes) {
            return fail(AstErrorCode::LimitExceeded,
                        path,
                        std::format("AST node limit exceeded (maximum {})", limits_.max_nodes));
        }

        auto const index{ast_.nodes.size()};
        auto& node{ast_.nodes.emplace_back()};
        if (s7_is_null(&scheme_, value) || s7_is_pair(value)) {
            auto const first_child{children_.size()};
            auto const first_pair{spine_.size()};
            auto tail{value};
            while (s7_is_pair(tail)) {
                if (!active_.insert(tail).second) {
                    return fail(AstErrorCode::CyclicStructure, path, "Cyclic Scheme structure");
                }
                if (edge_count_ >= limits_.max_child_indices) {
                    return fail(
                        AstErrorCode::LimitExceeded, path, "AST child index limit exceeded");
                }
                ++edge_count_;
                spine_.push_back(tail);
                auto const child{copy(s7_car(tail),
                                      depth + 1,
                                      std::format("{}[{}]", path, children_.size() - first_child))};
                if (!child) {
                    return child;
                }
                children_.push_back(*child);
                tail = s7_cdr(tail);
            }
            if (!s7_is_null(&scheme_, tail)) {
                return fail(AstErrorCode::ImproperList, path, "Expected a proper list");
            }
            for (auto const pair : spine_.view().subspan(first_pair)) {
                active_.erase(pair);
            }
            spine_.resize(first_pair);

            node.offset = ast_.child_indices.size();
            node.count = children_.size() - first_child;
            ast_.child_indices.push_back(children_.view().subspan(first_child));
            children_.resize(first_child);
        } else if (s7_is_vector(value)) {
            if (s7_vector_rank(value) != 1) {
                return fail(
                    AstErrorCode::UnsupportedValue, path, "Expected a one-dimensional vector");
            }
            if (!active_.insert(value).second) {
                return fail(AstErrorCode::CyclicStructure, path, "Cyclic Scheme vector");
            }

            auto const count{static_cast<std::size_t>(s7_vector_length(value))};
            if (count > limits_.max_child_indices - edge_count_) {
                return fail(AstErrorCode::LimitExceeded, path, "AST child index limit exceeded");
            }
            node.kind = NodeKind::Vector;
            node.offset = ast_.child_indices.size();
            node.count = static_cast<std::uint32_t>(count);
            edge_count_ += node.count;
            auto const children{ast_.child_indices.add_uninitialised(node.count)};
            for (std::size_t i{}; i < count; ++i) {
                auto const child{copy(s7_vector_ref(&scheme_, value, static_cast<s7_int>(i)),
                                      depth + 1,
                                      std::format("{}[{}]", path, i))};
                if (!child) {
                    return child;
                }
                children[i] = *child;
            }
            active_.erase(value);
        } else if (s7_is_keyword(value) || s7_is_symbol(value) || s7_is_string(value)) {
            std::string_view text;
            if (s7_is_string(value)) {
                node.kind = NodeKind::String;
                text = {s7_string(value), static_cast<std::size_t>(s7_string_length(value))};
            } else {
                node.kind = s7_is_keyword(value) ? NodeKind::Keyword : NodeKind::Symbol;
                text = s7_symbol_name(value);
                if (node.kind == NodeKind::Keyword && text.starts_with(':')) {
                    text.remove_prefix(1);
                }
            }
            if (text.size() > limits_.max_text_bytes - ast_.text_bytes.size()) {
                return fail(AstErrorCode::LimitExceeded, path, "AST text limit exceeded");
            }
            node.offset = static_cast<std::uint32_t>(ast_.text_bytes.size());
            node.count = static_cast<std::uint32_t>(text.size());
            ast_.text_bytes.append(text);
        } else if (s7_is_boolean(value)) {
            node.kind = NodeKind::Boolean;
            node.offset = ast_.booleans.size();
            node.count = 1;
            ast_.booleans.push_back(static_cast<std::uint8_t>(s7_boolean(&scheme_, value)));
        } else if (s7_is_integer(value)) {
            node.kind = NodeKind::Integer;
            node.offset = ast_.integers.size();
            node.count = 1;
            ast_.integers.push_back(s7_integer(value));
        } else if (s7_is_rational(value)) {
            node.kind = NodeKind::Ratio;
            node.offset = ast_.ratios.size();
            node.count = 1;
            ast_.ratios.push_back(Ratio{s7_numerator(value), s7_denominator(value)});
        } else if (s7_is_real(value)) {
            node.kind = NodeKind::Real;
            node.offset = ast_.reals.size();
            node.count = 1;
            ast_.reals.push_back(s7_real(value));
        } else {
            return fail(AstErrorCode::UnsupportedValue, path, "Unsupported evaluated Scheme value");
        }

        return index;
    }

    s7_scheme& scheme_;
    AstLimits limits_;
    Ast ast_;
    AstDiagnostics errors_{};
    std::unordered_set<s7_pointer> active_{};
    FrameArray<NodeIndex> children_;
    FrameArray<s7_pointer> spine_;
    std::uint32_t edge_count_{};
};
}

auto materialize_ast(s7_scheme& scheme, s7_cell* const value, AstLimits const limits) -> AstResult {
    return Materializer{scheme, limits}.run(value);
}
}
