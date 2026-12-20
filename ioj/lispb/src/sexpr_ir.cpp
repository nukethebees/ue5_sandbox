#include <lispb/sexpr_ir.h>

#include <ioj/index_span.h>

#include <lispb/form_builder.h>

#include <cassert>
#include <cstdint>

namespace lispb {

auto SExprIR::atom(std::string_view value) -> Expr {
    return text_expr(SExprKind::atom, value);
}

auto SExprIR::string(std::string_view value) -> Expr {
    return text_expr(SExprKind::string, value);
}

auto SExprIR::quote(Expr value) -> Expr {
    assert(value);

    auto const result{handle(SExprKind::quote, quotes_.size())};
    quotes_.push_back(value);

    return result;
}

auto SExprIR::list(std::span<Expr const> values) -> Expr {
    return save_list(values, {}, {});
}

auto SExprIR::list(std::initializer_list<Expr> values) -> Expr {
    return list(std::span<Expr const>{values});
}

auto SExprIR::form(std::string_view head, std::initializer_list<Expr> positional) -> FormBuilder {
    return FormBuilder{*this, atom(head), positional};
}

auto SExprIR::handle(SExprKind kind, std::size_t index) -> Expr {
    assert(index <= Expr::index_mask);
    return Expr{(static_cast<std::uint32_t>(kind) << Expr::kind_shift) |
                static_cast<std::uint32_t>(index)};
}

auto SExprIR::text_expr(SExprKind kind, std::string_view value) -> Expr {
    auto const result{handle(kind, text_ranges_.size())};
    text_ranges_.push_back(
        {static_cast<std::uint32_t>(text_bytes_.size()), static_cast<std::uint32_t>(value.size())});
    text_bytes_.append(value);

    return result;
}

auto SExprIR::text(std::size_t index) const -> std::string_view {
    auto const range{text_ranges_[index]};
    return std::string_view{text_bytes_}.substr(range.offset, range.count);
}

auto SExprIR::save_children(std::span<Expr const> values) -> ioj::IndexSpan {
    ioj::IndexSpan const range{static_cast<std::uint32_t>(children_.size()),
                               static_cast<std::uint32_t>(values.size())};
    children_.insert(children_.end(), values.begin(), values.end());

    return range;
}

auto SExprIR::children(ioj::IndexSpan range) const -> std::span<Expr const> {
    return std::span{children_}.subspan(range.offset, range.count);
}

auto SExprIR::save_list(std::span<Expr const> header,
                        std::span<Expr const> values,
                        std::span<ioj::IndexSpan const> rows) -> Expr {
    auto const result{handle(SExprKind::list, list_headers_.size())};
    auto const saved_header{save_children(header)};
    auto const saved_values{save_children(values)};
    ioj::IndexSpan const saved_rows{static_cast<std::uint32_t>(rows_.size()),
                                    static_cast<std::uint32_t>(rows.size())};

    for (auto const row : rows) {
        rows_.push_back({saved_values.offset + row.offset, row.count});
    }

    list_headers_.push_back(saved_header);
    list_rows_.push_back(saved_rows);

    return result;
}
}
