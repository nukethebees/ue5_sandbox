#pragma once

#include <ioj/ascii.h>
#include <ioj/levels/identifiers.h>
#include <ioj/strings.h>

#include <bee/form_builder.h>

#include <algorithm>
#include <string_view>

namespace ioj::levels {
inline auto write_symbol(bee::SExprIR& ir, std::string_view symbol) -> bee::Expr {
    if (!symbol.empty() && symbol.front() >= 'a' && symbol.front() <= 'z' &&
        std::ranges::all_of(symbol, is_lowercase_symbol_character)) {
        return ir.quote(symbol);
    }
    return ir.form("string->symbol", {ir.string(symbol)}).build();
}

inline auto write(bee::SExprIR& ir, LevelId const& id) -> bee::Expr {
    return write_symbol(ir, id.value);
}

inline auto write(bee::SExprIR& ir, EntityId id, Strings const& strings) -> bee::Expr {
    auto const symbol{strings.view(id.value)};
    return write_symbol(ir, symbol.as_view());
}
}
