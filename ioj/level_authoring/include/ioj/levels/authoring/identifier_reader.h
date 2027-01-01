#pragma once

#include <ioj/ascii.h>
#include <ioj/frame_array.h>
#include <ioj/levels/identifiers.h>
#include <ioj/require.h>
#include <ioj/s7/reader.h>
#include <ioj/strings.h>

#include <algorithm>
#include <string>
#include <utility>

namespace ioj::s7 {
inline auto read_lowercase_symbol(Ast const& ast, NodeIndex node) -> std::string {
    std::string result{read_symbol(ast, node)};
    std::ranges::transform(result, result.begin(), ioj::tolower);
    return result;
}

template <>
struct TypeReader<levels::LevelId> {
    static auto read(Ast const& ast, NodeIndex const node, ReadMode) -> levels::LevelId {
        auto value{read_lowercase_symbol(ast, node)};
        require(!value.empty(), "Symbol must not be empty");
        return levels::LevelId{std::move(value)};
    }
};

template <>
struct TypeReader<levels::EntityId> {
    static auto read(Ast const& ast, NodeIndex node, ReadMode, Strings& strings)
        -> levels::EntityId {
        auto const symbol{read_symbol(ast, node)};
        require(!symbol.empty(), "Symbol must not be empty");
        if (std::ranges::none_of(symbol, ioj::isupper)) {
            return {strings.intern(symbol)};
        }

        FrameArray<char> lowercase;
        for (auto c : symbol) {
            lowercase.push_back(ioj::tolower(c));
        }
        return {strings.intern({lowercase.data(), lowercase.size()})};
    }
};

}
