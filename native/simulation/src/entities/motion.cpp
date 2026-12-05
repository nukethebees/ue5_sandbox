#include "motion_kernels.h"
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/entities/motion_table.h>

#include <hwy/targets.h>

namespace ioj::sim {
void integrate_motion(EntityTables& tables, double dt) {
    static bool const avx2{(hwy::SupportedTargets() & HWY_AVX2) != 0};
    for (auto type : {EntityType::PlayerShip,
                      EntityType::Fighter,
                      EntityType::CapitalShip,
                      EntityType::RepairCraft,
                      EntityType::Transport,
                      EntityType::Missile}) {
        auto const positions{tables.locations.view(type).columns};
        if (type == EntityType::PlayerShip && !positions[0].empty() &&
            is_dead(tables.health.health(EntityId{0, type}))) {
            continue;
        }
        auto const velocities{tables.velocities.const_view(type).columns};
        for (std::size_t axis{}; axis < positions.size(); ++axis) {
            auto const p{positions[axis]};
            auto const v{velocities[axis]};
            assert(p.size() == v.size());
            if (avx2) {
                motion::advance_avx2(p, v, dt);
            } else {
                auto const count{p.size()};
                for (std::size_t row{}; row < count; ++row) {
                    p[row] += v[row] * dt;
                }
            }
        }
    }
    tables.orientations.commit_planned();
}
}
