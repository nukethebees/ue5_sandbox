#pragma once

#include <ioj/require.h>
#include <ioj/s7/reader.h>
#include <ioj/srgb_colour.h>

#include <charconv>
#include <cstdint>
#include <string_view>
#include <system_error>
#include <utility>

namespace ioj::s7 {
template <>
struct TypeReader<SrgbColour> {
    static auto read(Ast const& ast, NodeIndex const node, ReadMode) -> SrgbColour {
        auto arguments{record_slots(ast, node, "colour", 1)};

        auto const value{arguments.front()};

        require(ast.node(value).kind == NodeKind::String, "Expected a hexadecimal colour string");

        auto const hex{ast.text(value)};
        require((hex.size() == 7 || hex.size() == 9) && hex.front() == '#',
                "Expected #RRGGBB or #RRGGBBAA");

        std::uint32_t rgba{};
        auto const end{hex.data() + hex.size()};
        auto const result{std::from_chars(hex.data() + 1, end, rgba, 16)};
        require(result.ec == std::errc{} && result.ptr == end, "Invalid hexadecimal colour");
        if (hex.size() == 7) {
            rgba = (rgba << 8) | 255u;
        }
        return SrgbColour{static_cast<std::uint8_t>(rgba >> 24),
                          static_cast<std::uint8_t>(rgba >> 16),
                          static_cast<std::uint8_t>(rgba >> 8),
                          static_cast<std::uint8_t>(rgba)};
    }
};
}
