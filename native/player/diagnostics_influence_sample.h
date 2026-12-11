#pragma once

#include <ioj/vector_value_math.h>

#include <algorithm>
#include <cmath>

namespace ioj::influence_diagnostics {
enum class Projection { Lattice, Maximum, Sum, Slice };

struct InfluenceSample {
    void project(InfluenceSample const& layer, Projection projection) {
        if (projection == Projection::Sum) {
            value += layer.value;
            weighted_colour += layer.weighted_colour;
        } else if (layer.value > value) {
            *this = layer;
        }
    }

    auto display_colour() const -> Vector3f {
        if (value <= 0.f) {
            return {};
        }
        auto rgb{weighted_colour / value};
        for (auto& channel : rgb.elements) {
            auto const linear{std::clamp(channel, 0.f, 1.f)};
            channel = linear <= 0.0031308f ? 12.92f * linear
                                           : 1.055f * std::pow(linear, 1.f / 2.4f) - 0.055f;
        }
        return rgb;
    }

    float value{};
    Vector3f weighted_colour{};
};

inline auto strongest_edge(InfluenceSample a, InfluenceSample b) -> InfluenceSample {
    return std::abs(a.value) >= std::abs(b.value) ? a : b;
}
}
