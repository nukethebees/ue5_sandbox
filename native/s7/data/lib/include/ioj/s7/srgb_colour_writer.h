#pragma once

#include <ioj/s7/writer.h>
#include <ioj/srgb_colour.h>

#include <format>

namespace ioj::s7 {
template <>
struct TypeWriter<SrgbColour> {
    static auto write(SExprIR& ir, SrgbColour const colour, SrgbColour const*) -> Expr {
        auto hex{std::format("#{:02X}{:02X}{:02X}", colour.r, colour.g, colour.b)};
        if (colour.a != 255) {
            hex += std::format("{:02X}", colour.a);
        }
        return ir.form("colour", {ir.string(hex)}).build();
    }
};
}
