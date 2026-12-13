#pragma once

#include <cmath>
#include <concepts>
#include <cstdint>
#include <numbers>

namespace ioj::native_math {
template <std::floating_point T>
auto is_nearly_zero(T const x, T const y, T const z, T const tolerance) noexcept -> bool {
    return std::abs(x) <= tolerance && std::abs(y) <= tolerance && std::abs(z) <= tolerance;
}

template <typename T>
auto size_squared(T const x, T const y, T const z) noexcept -> T {
    return x * x + y * y + z * z;
}

template <typename T>
auto dot_product(T const ax, T const ay, T const az, T const bx, T const by, T const bz) noexcept
    -> T {
    return ax * bx + ay * by + az * bz;
}

template <typename T>
void add_scaled_product_in_place(T* dst_x,
                                 T* dst_y,
                                 T* dst_z,
                                 T const* a_x,
                                 T const* a_y,
                                 T const* a_z,
                                 T const* b,
                                 T const scale,
                                 std::uint32_t const count) noexcept {
    for (std::uint32_t i{}; i < count; ++i) {
        dst_x[i] += a_x[i] * b[i] * scale;
        dst_y[i] += a_y[i] * b[i] * scale;
        dst_z[i] += a_z[i] * b[i] * scale;
    }
}

template <typename T>
void dot_product_vector(T* out,
                        T const* ax,
                        T const* ay,
                        T const* az,
                        T const* bx,
                        T const* by,
                        T const* bz,
                        std::uint32_t const count) noexcept {
    for (std::uint32_t i{}; i < count; ++i) {
        out[i] = dot_product(ax[i], ay[i], az[i], bx[i], by[i], bz[i]);
    }
}

template <std::floating_point T>
void direction_and_distance(T* out_x,
                            T* out_y,
                            T* out_z,
                            T* out_distance,
                            T const* from_x,
                            T const* from_y,
                            T const* from_z,
                            T const* to_x,
                            T const* to_y,
                            T const* to_z,
                            std::uint32_t const count) noexcept {
    constexpr auto small_number{static_cast<T>(1.0e-8)};
    for (std::uint32_t i{}; i < count; ++i) {
        auto const dx{to_x[i] - from_x[i]};
        auto const dy{to_y[i] - from_y[i]};
        auto const dz{to_z[i] - from_z[i]};
        auto const squared{size_squared(dx, dy, dz)};
        if (squared <= small_number) {
            out_x[i] = T{};
            out_y[i] = T{};
            out_z[i] = T{};
            if (out_distance) {
                out_distance[i] = T{};
            }
            continue;
        }
        auto const distance_value{std::sqrt(squared)};
        auto const inverse{T{1} / distance_value};
        out_x[i] = dx * inverse;
        out_y[i] = dy * inverse;
        out_z[i] = dz * inverse;
        if (out_distance) {
            out_distance[i] = distance_value;
        }
    }
}

template <std::floating_point T>
void to_rotations(T* pitches,
                  T* yaws,
                  T* rolls,
                  T const* xs,
                  T const* ys,
                  T const* zs,
                  std::uint32_t const count) noexcept {
    constexpr auto radians_to_degrees{T{180} / std::numbers::pi_v<T>};
    for (std::uint32_t i{}; i < count; ++i) {
        yaws[i] = std::atan2(ys[i], xs[i]) * radians_to_degrees;
        pitches[i] =
            std::atan2(zs[i], std::sqrt(xs[i] * xs[i] + ys[i] * ys[i])) * radians_to_degrees;
        rolls[i] = T{};
    }
}
}
