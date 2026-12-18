#pragma once
#include <ioj/index_span.h>

#include <lispb/expr.h>
#include <lispb/output_indices.h>
#include <lispb/output_lists.h>
#include <lispb/output_texts.h>
#include <lispb/serialized.h>

#include <concepts>
#include <format>
#include <initializer_list>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace lispb {
class FormBuilder;
class SExprRenderer;

// Expression handles remain valid while the IR grows. It owns all text spellings.
class SExprIR {
  public:
    auto atom(std::string_view value) -> Expr;
    template <Serialized T>
    auto atom(T value) -> Expr {
        return atom(to_serialized_string(value));
    }

    template <std::integral T>
        requires (!std::same_as<T, bool>)
    auto atom(T value) -> Expr {
        return atom(std::format("{}", value));
    }

    auto string(std::string_view value) -> Expr;
    auto quote(Expr value) -> Expr;
    auto quote(std::string_view value) -> Expr { return quote(atom(value)); }
    template <Serialized T>
    auto quote(T value) -> Expr {
        return quote(atom(value));
    }

    auto list(std::span<Expr const> values) -> Expr;
    auto list(std::initializer_list<Expr> values) -> Expr;
    template <std::ranges::input_range Range, typename Projection>
    auto list(Range const& values, Projection projection) -> Expr {
        std::vector<Expr> expressions;
        if constexpr (std::ranges::sized_range<Range const>) {
            expressions.reserve(std::ranges::size(values));
        }

        for (auto const& value : values) {
            expressions.push_back(projection(value));
        }

        return list(expressions);
    }

    auto form(std::string_view head, std::initializer_list<Expr> positional = {}) -> FormBuilder;
    template <Serialized T>
    auto form(T head, std::initializer_list<Expr> positional = {}) -> FormBuilder;

  private:
    friend FormBuilder, SExprRenderer;
    using TextId = output_detail::TextId;
    using ListId = output_detail::ListId;

    static auto handle(ExprKind kind, std::size_t index) -> Expr;
    auto text_expr(ExprKind kind, std::string_view value) -> Expr;
    auto text(TextId id) const -> std::string_view;
    auto save_children(std::span<Expr const> values) -> ioj::IndexSpan;
    auto children(ioj::IndexSpan range) const -> std::span<Expr const>;
    auto save_list(std::span<Expr const> header,
                   std::span<Expr const> values,
                   std::span<ioj::IndexSpan const> rows) -> Expr;

    output_detail::Texts texts_;
    output_detail::Lists lists_;
    std::vector<Expr> children_;
    std::vector<ioj::IndexSpan> rows_;
    std::vector<Expr> quotes_;
};
}
