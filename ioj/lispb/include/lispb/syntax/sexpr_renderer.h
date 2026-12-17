#pragma once

#include <lispb/syntax/expr.h>

#include <cstddef>
#include <span>
#include <string>
#include <string_view>

namespace lispb {
class SExprIR;

// The IR must outlive the renderer.
class SExprRenderer {
  public:
    explicit SExprRenderer(SExprIR const& ir)
        : ir_{ir} {}

    auto render(Expr value) const -> std::string;

  private:
    void append_string(std::string& output, std::string_view value) const;
    void append_values(std::string& output, std::span<Expr const> values, std::size_t depth) const;
    void append(std::string& output, Expr value, std::size_t depth) const;

    SExprIR const& ir_;
};
}
