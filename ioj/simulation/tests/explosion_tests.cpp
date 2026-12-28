#include "support/collision_agent_storage.h"
#include <ioj/sim/explosions/explosions.h>
#include <ioj/sim/health_manager.h>
#include <ioj/sim/levels/blast_kind.h>
#include <ioj/sim/missiles/missiles.h>
#include <ioj/sim/time/sim_clock.h>

#include <gtest/gtest.h>

#include <memory_resource>

namespace ioj::sim::tests {
TEST(ExplosionSystem, DamageStacksAndHitsTouchingBoxesOnce) {
    CollisionQueryFixture fixture;
    auto const player{fixture.owners.spawn(EntityType::PlayerShip, {}, {}, 500)};
    auto const edge{fixture.owners.spawn(EntityType::CapitalShip, {100, 0, 0}, {}, 250)};
    auto const outside{fixture.owners.spawn(EntityType::Turret, {100, 100, 0})};
    fixture.owners.refresh(fixture.queries);

    auto& memory{*std::pmr::new_delete_resource()};
    ExplosionSystem queue{memory};
    Missiles missiles{memory, {}, SimClock{}};
    HealthManager manager;
    HealthManager::Removals removals;
    auto& tables{fixture.owners.entity_tables};
    auto& ledger{fixture.owners.ledger};
    auto const resolve{[&](SimTick tick) {
        queue.resolve(fixture.queries, manager);
        manager.resolve_changes(tables, ledger, missiles, queue, tick, removals);
    }};

    queue.initialise({100, PositiveFinite<float>{90.f}}, {250, PositiveFinite<float>{90.f}});
    queue.enqueue({{}, BlastKind::Missile, player});
    queue.enqueue({{}, BlastKind::Mine});
    resolve(SimTick{});
    EXPECT_EQ(tables.healths()[player], Health{150});
    EXPECT_EQ(tables.healths()[edge], Health{0});
    EXPECT_EQ(tables.healths()[outside], Health{100});
    EXPECT_EQ(ledger.kills(player), 1U);

    resolve(SimTick{1});
    EXPECT_EQ(tables.healths()[player], Health{150});
}
}
