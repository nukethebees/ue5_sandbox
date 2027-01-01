#pragma once
#include <ioj/expr_kind.h>
#include <ioj/levels/logic_indices.h>
#include <ioj/virtual_array.h>
namespace ioj::levels {
struct NotExpr {
    auto operator==(NotExpr const&) const -> bool = default;
    static constexpr auto type() -> ExprKind { return ExprKind::Not; }
    VirtualArray<ExprIndex> children{};
};
}
