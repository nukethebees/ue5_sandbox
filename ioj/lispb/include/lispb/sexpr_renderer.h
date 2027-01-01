#pragma once

#include <ioj/string_storage.h>

#include <lispb/expr.h>

#include <cstddef>
#include <span>
#include <string_view>

namespace lispb {
class SExprIR;

// The IR must outlive the renderer.
class SExprRenderer {
  public:
    explicit SExprRenderer(SExprIR const& ir)
        : ir_{ir} {}

    auto render(ioj::StringStorage& output, Expr value) const -> std::string_view;

  private:
    void append_string(ioj::StringStorage& output, std::string_view value) const;
    void append_values(ioj::StringStorage& output,
                       std::span<Expr const> values,
                       std::size_t depth) const;
    void append(ioj::StringStorage& output, Expr value, std::size_t depth) const;

    SExprIR const& ir_;
};
}
