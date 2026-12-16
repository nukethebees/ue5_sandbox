#pragma once

#include <ioj/ascii.h>
#include <ioj/levels/identifiers.h>

#include <lispb/syntax/form_builder.h>

#include <algorithm>

namespace ioj::levels {
template <Identifier Id>
auto write(lispb::SExprIR& ir, Id const& value) -> lispb::Expr {
    auto const& symbol{value.value};
    if (!symbol.empty() && symbol.front() >= 'a' && symbol.front() <= 'z' &&
        std::ranges::all_of(symbol, is_lowercase_symbol_character)) {
        return ir.quote(symbol);
    }
    return ir.form("string->symbol", {ir.string(symbol)}).build();
}
}
