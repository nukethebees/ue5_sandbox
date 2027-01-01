#pragma once

namespace ioj::presentation {
struct Color4f {
    float r{};
    float g{};
    float b{};
    float a{1.f};

    auto operator==(Color4f const&) const -> bool = default;
};
}
