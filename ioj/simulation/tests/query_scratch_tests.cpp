#include "support/simulation_test_support.h"
#include <ioj/bridge/level_frame.h>
#include <ioj/memory/bump_resource.h>
#include <ioj/presentation/hud_model.h>
#include <ioj/sim/levels/level_memory_manager.h>
#include <ioj/sim/memory/game_memory.h>

#include <gtest/gtest.h>

#include <memory_resource>
#include <optional>

namespace ioj::sim::tests {
TEST(LevelLifetime, DisconnectsHudAndReleasesLevelMemoryBeforeReusingArena) {
    GameMemory upstream{*std::pmr::new_delete_resource()};
    auto const fixture{make_fixture()};
    presentation::HudModel hud;
    {
        memory::BumpResource arena{LevelMemoryManager::default_level_memory_capacity_bytes,
                                   upstream};
        auto const baseline{upstream.stats().live_bytes};

        for (unsigned run{}; run < 3; ++run) {
            SimulationScenario data{make_simulation_data(fixture)};
            add_player_spawn(data, make_player_spawn(fixture));
            {
                std::optional<ioj::sim::LevelResult> level_tick_zero_result;
                LevelSim level{std::move(data).compile(), arena, level_tick_zero_result};
                bridge::LevelFrameStorage storage;
                auto const frame{bridge::level_frame(level, storage)};
                hud.initialise(frame.entity_counts, frame.player);
                ASSERT_TRUE(hud.active());
                hud.deactivate();
            }

            EXPECT_FALSE(hud.active());
            EXPECT_EQ(upstream.stats().live_bytes, baseline);
            arena.reset();
            EXPECT_EQ(arena.used_bytes(), 0u);
        }
    }

    EXPECT_EQ(upstream.stats().live_bytes, 0u);
}
}
