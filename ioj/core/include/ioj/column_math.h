#pragma once

#include <ioj/math_types.h>
#include <ioj/rotator_types.h>

#include <concepts>
#include <cstdint>

namespace ioj {
template <typename View>
concept VectorColumns = requires(View const& view) {
    view.xs();
    view.ys();
    view.zs();
    view.size();
};

template <VectorColumns View>
auto vector_at(View const& view, std::uint32_t const index) -> Vector3f {
    return Vector3f{view.xs()[index], view.ys()[index], view.zs()[index]};
}

template <VectorColumns View>
void set_vector(
    View&& view, std::uint32_t const index, float const x, float const y, float const z) {
    view.xs()[index] = x;
    view.ys()[index] = y;
    view.zs()[index] = z;
}

template <VectorColumns View>
void set_vector(View&& view, std::uint32_t const index, Vector3f const value) {
    set_vector(view, index, value.x(), value.y(), value.z());
}

template <typename View>
    requires requires(View const& view) {
        view.pitches();
        view.yaws();
        view.rolls();
        view.size();
    }
auto rotation_at(View const& view, std::uint32_t const index) -> Rotator3f {
    return {view.pitches()[index], view.yaws()[index], view.rolls()[index]};
}

template <typename View>
    requires requires(View const& view) {
        view.pitches();
        view.yaws();
        view.rolls();
        view.size();
    }
void set_rotation(View&& view, std::uint32_t const index, Rotator3f const value) {
    view.pitches()[index] = value.pitch;
    view.yaws()[index] = value.yaw;
    view.rolls()[index] = value.roll;
}
}
