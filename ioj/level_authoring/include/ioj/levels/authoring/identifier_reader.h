#pragma once

#include <ioj/ascii.h>
#include <ioj/levels/identifiers.h>
#include <ioj/require.h>
#include <ioj/s7/reader.h>

#include <algorithm>
#include <string>
#include <utility>

namespace ioj::s7 {
inline auto read_lowercase_symbol(Ast const& ast, NodeIndex node) -> std::string {
    std::string result{read_symbol(ast, node)};
    std::ranges::transform(result, result.begin(), ioj::tolower);
    return result;
}

template <levels::Identifier Id>
struct TypeReader<Id> {
    static auto read(Ast const& ast, NodeIndex const node, ReadMode) -> Id {
        auto value{read_lowercase_symbol(ast, node)};
        require(!value.empty(), "Symbol must not be empty");
        return Id{std::move(value)};
    }
};

}
