#include <ioj/enum_traits.h>
#include <ioj/levels/team.h>
#include <ioj/math_types.h>
#include <ioj/memory/virtual_region.h>
#include <ioj/sim/entities/entity_death_info.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/entities/entity_life_state.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/entities/health_type.h>
#include <ioj/sim/entities/team_table.h>
#include <ioj/sim/sim_tick.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace ioj::sim::tests {
TEST(EntityLedger, IndependentLifetimeTeamBatches) {
    using enum EntityType;
    EntityLedger ledger;
    TeamTable teams;
    auto const& stored{teams};
    auto const check_sizes{[&] {
        for (auto const type : EnumTraits<EntityType>::values) {
            EXPECT_EQ(ledger.history(type).size(), ledger.issued_counts()[type]);
        }

        for (auto const type : entity_type_team_agent_values) {
            EXPECT_EQ(stored.size(type), ledger.issued_counts()[type]);
        }
    }};
    for (auto const type : EnumTraits<EntityType>::values) {
        EXPECT_EQ(ledger.history(type).size(), 0u);
    }

    for (auto const type : entity_type_team_agent_values) {
        EXPECT_TRUE(stored.values(type).empty());
    }

    constexpr std::array turret_teams{Team::Red, Team::Blue};
    std::array<EntityId, 2> turrets;
    ledger.record_spawns(teams, Turret, turret_teams, turrets);
    check_sizes();
    EXPECT_EQ(turrets[0], (EntityId{0, Turret}));
    EXPECT_EQ(turrets[1], (EntityId{1, Turret}));

    constexpr std::array fighter_teams{Team::Blue, Team::Yellow};
    std::array<EntityId, 2> fighters;
    ledger.record_spawns(teams, Fighter, fighter_teams, fighters);
    check_sizes();
    ASSERT_EQ(fighters[0], (EntityId{0, Fighter}));
    ASSERT_EQ(fighters[1], (EntityId{1, Fighter}));

    constexpr std::array capital_teams{Team::Yellow, Team::Red};
    std::array<EntityId, 2> capitals;
    ledger.record_spawns(teams, CapitalShip, capital_teams, capitals);
    check_sizes();
    EXPECT_EQ(capitals[0], (EntityId{0, CapitalShip}));
    EXPECT_EQ(capitals[1], (EntityId{1, CapitalShip}));

    constexpr auto batch_size{memory::commitment_granularity / sizeof(Team)};
    std::vector<EntityId> reinforcements(batch_size);
    ledger.record_spawns(teams, Fighter, Team::Green, reinforcements);
    check_sizes();
    EXPECT_EQ(reinforcements.front(), (EntityId{2, Fighter}));
    EXPECT_EQ(reinforcements.back(), (EntityId{batch_size + 1, Fighter}));

    EXPECT_TRUE(std::ranges::equal(stored.values(Turret), turret_teams));
    EXPECT_TRUE(std::ranges::equal(stored.values(CapitalShip), capital_teams));
    auto const values{stored.values(Fighter)};
    ASSERT_EQ(values.size(), fighters.size() + batch_size);
    EXPECT_EQ(stored[fighters[0]], Team::Blue);
    EXPECT_EQ(stored[fighters[1]], Team::Yellow);
    EXPECT_TRUE(std::ranges::all_of(values.subspan(fighters.size()),
                                    [](Team team) { return team == Team::Green; }));

    auto const& alive{ledger.count_alive_per_team_and_type()};
    EXPECT_EQ((alive[Team::Red, Turret]), 1);
    EXPECT_EQ((alive[Team::Blue, Turret]), 1);
    EXPECT_EQ((alive[Team::Yellow, CapitalShip]), 1);
    EXPECT_EQ((alive[Team::Red, CapitalShip]), 1);
    EXPECT_EQ((alive[Team::Blue, Fighter]), 1);
    EXPECT_EQ((alive[Team::Yellow, Fighter]), 1);
    EXPECT_EQ((alive[Team::Green, Fighter]), batch_size);
}

TEST(EntityLedger, IndependentHistoryBatches) {
    using enum EntityType;
    EntityLedger ledger;
    TeamTable teams;
    EntityId fighter;
    ledger.record_spawns(teams, Fighter, Team::Blue, {&fighter, 1});
    ASSERT_EQ(fighter, (EntityId{0, Fighter}));
    EXPECT_EQ(ledger.history(Missile).size(), 0u);

    EntityId missile;
    ledger.record_spawns(Missile, {&missile, 1});
    ASSERT_EQ(missile, (EntityId{0, Missile}));
    EXPECT_EQ(ledger.life_state(fighter), LifeState::Alive);
    EXPECT_EQ(ledger.life_state(missile), LifeState::Alive);

    EntityDeathInfo deaths;
    constexpr Vector3f location{1, 2, 3};
    ledger.record_death(teams, missile, fighter, location, SimTick{7}, deaths);
    ledger.record_spawns(teams, Fighter, Team::Blue, {});
    ledger.record_spawns(Missile, {});
    ASSERT_EQ(ledger.history(Fighter).size(), 1u);
    ASSERT_EQ(ledger.history(Missile).size(), 1u);

    constexpr std::uint32_t batch_size{memory::commitment_granularity / sizeof(Vector3f)};
    std::vector<EntityId> missiles(batch_size);
    ledger.record_spawns(Missile, missiles);
    EXPECT_EQ(ledger.history(Fighter).size(), 1u);
    EXPECT_EQ(ledger.issued_counts()[Missile], batch_size + 1);
    for (std::uint32_t i{}; i < batch_size; ++i) {
        ASSERT_EQ(missiles[i], (EntityId{i + 1, Missile}));
    }

    EntityId reinforcement;
    ledger.record_spawns(teams, Fighter, Team::Green, {&reinforcement, 1});
    EXPECT_EQ(reinforcement, (EntityId{1, Fighter}));
    ASSERT_EQ(ledger.history(Fighter).size(), 2u);
    EXPECT_EQ(ledger.kills(fighter), 1u);
    EXPECT_EQ(ledger.life_state(fighter), LifeState::Alive);
    EXPECT_EQ(ledger.kills(reinforcement), 0u);

    auto const& history{ledger.history(Missile)};
    ASSERT_EQ(history.size(), batch_size + 1);
    EXPECT_EQ(ledger.life_state(missile), LifeState::Combat);
    EXPECT_EQ(history.death_ticks()[0], SimTick{7});
    EXPECT_EQ(history.death_locations()[0], location);
    EXPECT_TRUE(std::ranges::all_of(std::span{history.kills(1), batch_size},
                                    [](auto count) { return count == 0; }));
    EXPECT_TRUE(std::ranges::all_of(std::span{history.life_state(1), batch_size},
                                    [](auto state) { return state == LifeState::Alive; }));
    EXPECT_TRUE(std::ranges::all_of(std::span{history.death_ticks(1), batch_size},
                                    [](auto tick) { return tick == SimTick{}; }));
    EXPECT_TRUE(std::ranges::all_of(std::span{history.death_locations(1), batch_size},
                                    [](auto value) { return value == Vector3f{}; }));
}

TEST(EntityLedger, PreservesKillCountsAfterDeath) {
    using enum EntityType;
    EntityTables indexes;
    EntityLedger ledger;
    EXPECT_EQ(ledger.count_alive(), 0);

    EntityId killer;
    ledger.record_spawns(indexes.teams(), Turret, Team::Green, {&killer, 1});
    indexes.append(Turret, killer.index(), 1, Health{10});
    EXPECT_EQ(ledger.kills(killer), 0);

    EntityId first_victim;
    ledger.record_spawns(indexes.teams(), CapitalShip, Team::Yellow, {&first_victim, 1});
    EXPECT_EQ(ledger.count_alive(), 2);

    EntityDeathInfo deaths;
    constexpr std::array locations{Vector3f{1, 2, 3}, Vector3f{4, 5, 6}, Vector3f{7, 8, 9}};
    ledger.record_death(indexes.teams(), first_victim, killer, locations[0], SimTick{4}, deaths);
    ledger.record_death(indexes.teams(), killer, {}, locations[1], SimTick{5}, deaths);
    indexes.remove({&killer, 1});
    EXPECT_TRUE(indexes.ids(Turret).empty());
    EXPECT_EQ(ledger.kills(killer), 1u);
    EXPECT_EQ(ledger.count_kills(Team::Green), 1u);

    EntityId second_victim;
    ledger.record_spawns(indexes.teams(), Fighter, Team::Blue, {&second_victim, 1});
    EXPECT_EQ(ledger.count_alive(), 1);
    ledger.record_death(indexes.teams(), second_victim, killer, locations[2], SimTick{6}, deaths);
    EXPECT_EQ(ledger.count_alive(), 0);

    EntityId replacement;
    ledger.record_spawns(indexes.teams(), Turret, Team::Red, {&replacement, 1});
    indexes.append(Turret, replacement.index(), 1, Health{10});
    EXPECT_EQ(replacement, (EntityId{1, Turret}));
    EXPECT_EQ(ledger.life_state(replacement), LifeState::Alive);
    EXPECT_EQ(ledger.kills(replacement), 0u);
    EXPECT_EQ(ledger.kills(killer), 2u);
    EXPECT_EQ(ledger.count_kills(Team::Green), 2u);

    constexpr std::array reasons{DeathReason::Combat, DeathReason::Unknown, DeathReason::Combat};
    std::array const victims{first_victim, killer, second_victim};
    std::array const killers{killer, EntityId{}, killer};
    EXPECT_TRUE(std::ranges::equal(std::span{deaths.reasons(), deaths.size()}, reasons));
    EXPECT_TRUE(std::ranges::equal(std::span{deaths.victims(), deaths.size()}, victims));
    EXPECT_TRUE(std::ranges::equal(std::span{deaths.killers(), deaths.size()}, killers));
    EXPECT_TRUE(std::ranges::equal(std::span{deaths.locations(), deaths.size()}, locations));

    auto const check_death{[&](EntityId id, LifeState state, SimTick tick, Vector3f location) {
        EXPECT_EQ(ledger.life_state(id), state);
        auto const& history{ledger.history(id.entity_type())};
        EXPECT_EQ(history.death_ticks()[id.index()], tick);
        EXPECT_EQ(history.death_locations()[id.index()], location);
    }};
    check_death(first_victim, LifeState::Combat, SimTick{4}, locations[0]);
    check_death(killer, LifeState::Unknown, SimTick{5}, locations[1]);
    check_death(second_victim, LifeState::Combat, SimTick{6}, locations[2]);
}

TEST(EntityLedger, IssuingOnePlayerExhaustsTheLifetimeBudget) {
    EntityTables tables;
    EntityLedger ledger;
    constexpr auto type{EntityType::PlayerShip};
    EXPECT_EQ(tables.available(type, ledger), 1u);

    EntityId player;
    ledger.record_spawns(tables.teams(), type, Team::Blue, {&player, 1});
    EXPECT_EQ(tables.available(type, ledger), 0u);
    EXPECT_DEATH(ledger.record_spawns(tables.teams(), type, Team::Blue, {&player, 1}),
                 "exhausted its level lifetime ID budget");
}

TEST(EntityLedger, RejectsUnknownIdentities) {
    using enum EntityType;
    EntityLedger ledger;
    TeamTable teams;
    EntityId fighter;
    ledger.record_spawns(teams, Fighter, Team::Blue, {&fighter, 1});
    EXPECT_TRUE(ledger.is_valid_unique_id(fighter));

    constexpr EntityId unissued{1, Fighter};
    constexpr EntityId other_type{0, Missile};
    EXPECT_FALSE(ledger.is_valid_unique_id({}));
    EXPECT_FALSE(ledger.is_valid_unique_id(unissued));
    EXPECT_FALSE(ledger.is_valid_unique_id(other_type));

    EntityDeathInfo deaths;
    constexpr auto diagnostic{"Combat accounting references unknown entity ID"};
    EXPECT_DEATH(ledger.life_state({}), diagnostic);
    EXPECT_DEATH(ledger.kills(unissued), diagnostic);
    EXPECT_DEATH(ledger.record_death(teams, other_type, {}, {}, {}, deaths), diagnostic);
    EXPECT_DEATH(ledger.record_death(teams, fighter, other_type, {}, {}, deaths), diagnostic);
}

} // namespace ioj::sim::tests
