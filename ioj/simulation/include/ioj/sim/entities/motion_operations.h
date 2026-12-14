#pragma once
#include <ioj/parallel_for.h>
#include <ioj/quaternion.h>
#include <ioj/sim/entities/motion_table.h>
#include <ioj/sim/entities/turning_orientations_table.h>

#include <algorithm>
#include <cmath>

namespace ioj::sim {
inline void update_orientations(TurningOrientationsTable::CompactView rows) {
    auto const current{rows.view_current().resolve()};
    auto const desired{rows.view_desired().resolve()};
    auto const fractions{rows.fractions()};
    parallel_for(rows.num(), [=](std::uint32_t first, std::uint32_t end) {
        for (auto i{first}; i < end; ++i) {
            auto const a{current[i]};
            auto const b{desired[i]};
            if (a == b) {
                continue;
            }
            auto const product{dot(a, b)};
            auto const cosine{std::abs(product)};
            auto left{1.f - fractions[i]};
            auto right{fractions[i]};
            if (cosine < 0.9995f) {
                auto const angle{std::acos(cosine)};
                left = std::sin(left * angle);
                right = std::sin(right * angle);
            }
            right = std::copysign(right, product);
            current.set(i,
                        normalized(Quaternion4f{a.x() * left + b.x() * right,
                                                a.y() * left + b.y() * right,
                                                a.z() * left + b.z() * right,
                                                a.w() * left + b.w() * right}));
        }
    });
}

inline void integrate_motion(MotionTable::CompactView rows, float dt) {
    auto const positions{rows.view_locations().resolve()};
    auto const velocities{rows.view_velocities().resolve()};
    auto const count{rows.num()};
    auto const advance{[=](auto p, auto v) {
        for (std::uint32_t i{}; i < count; ++i) {
            p[i] += v[i] * dt;
        }
    }};
    advance(positions.xs(), velocities.xs());
    advance(positions.ys(), velocities.ys());
    advance(positions.zs(), velocities.zs());
}
}
