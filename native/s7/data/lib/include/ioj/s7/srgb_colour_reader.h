#pragma once

#include <ioj/expected.h>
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
    static auto read(Reader const& reader, NodeIndex const node, std::string_view const path)
        -> ReadResult<SrgbColour> {
        auto arguments{positional_arguments(reader, node, "colour", path, 1)};
        if (!arguments) {
            return err<ReadResult<SrgbColour>>(std::move(arguments.error()));
        }

        auto const value{arguments->front()};
        auto const& ast{reader.ast()};
        if (ast.node(value).kind != NodeKind::String) {
            return read_error(
                AstErrorCode::InvalidType, path, "Expected a hexadecimal colour string");
        }

        auto const hex{ast.text(value)};
        if ((hex.size() != 7 && hex.size() != 9) || hex.front() != '#') {
            return read_error(AstErrorCode::InvalidType, path, "Expected #RRGGBB or #RRGGBBAA");
        }

        std::uint32_t rgba{};
        auto const end{hex.data() + hex.size()};
        auto const result{std::from_chars(hex.data() + 1, end, rgba, 16)};
        if (result.ec != std::errc{} || result.ptr != end) {
            return read_error(AstErrorCode::InvalidType, path, "Invalid hexadecimal colour");
        }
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
