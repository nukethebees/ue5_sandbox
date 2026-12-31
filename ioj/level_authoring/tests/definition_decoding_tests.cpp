#include "module_fixture.h"
#include "settings_diff.h"
#include <ioj/levels/authoring/definition_catalog.h>
#include <ioj/testing/math_diff.h>
#include <ioj/testing/structural_diff.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>

namespace ioj::levels::authoring::decoding_tests {
namespace {
constexpr char valid_camera_level[]{R"(
(level :settings game-settings
  :id 'camera-example
  :title "Camera Example"
  :camera (camera
    :target-entity-ids '(blue-capital red-capital)
    :distance 10000
    :offset-direction #(-1 -1 0.5))
  :entities (list
    (entity :id 'blue-capital :archetype 'capital-ship :team 'blue
      :position #(-1000 0 0) :rotation #(0 0 0))
    (entity :id 'red-capital :archetype 'capital-ship :team 'red
      :position #(1000 0 0) :rotation #(0 180 0))))
)"};
constexpr char scheduled_level[]{R"(
(level :settings game-settings
  :id 'scheduled-example
  :title "Scheduled Example"
  :camera (camera :target-entity-ids '(hero) :distance 1000 :offset-direction #(-1 0 0))
  :logic (logic (on :when (entity-destroyed 'enemy) :do (win 'blue)))
  :entities (list
    (entity :id 'hero :archetype 'capital-ship :team 'blue
      :position #(0 0 0) :rotation #(0 0 0))
    (entity :id 'enemy :archetype 'capital-ship :team 'red
      :position #(1000 0 0) :rotation #(0 180 0) :spawn-time-seconds 1.25)))
)"};
}

TEST(S7LevelDefinition, DecodesScheduledSpawnsAndRules) {
    auto const result{ioj::levels::authoring::tests::read_test_level(scheduled_level)};
    ASSERT_TRUE(result) << format_diagnostics(result.error());
    EXPECT_EQ(result->entities()[1].spawn_time_seconds, 1.25);
    ASSERT_EQ(result->logic().expressions[0].kind(), ExprKind::EntityDestroyed);
    EXPECT_EQ(result->logic().payloads.destroyed[result->logic().expressions[0].index()].entity,
              EntityId{"enemy"});
}

TEST(S7LevelDefinition, DecodesPlayerLevelMetadataAndPlacement) {
    auto const result{ioj::levels::authoring::tests::read_test_level(R"(
      (level :settings game-settings :id 'player-level :title "Player Level" :par-time 75.5 :player 'player
        :logic (logic (on :when (entity-destroyed 'enemy) :do (win 'blue)))
        :entities (list
          (entity :id 'player :archetype 'player-fighter :team 'blue
            :position #(100 200 300) :rotation #(0 45 0))
          (entity :id 'enemy :archetype 'capital-ship :team 'red
            :position #(-1000 0 0) :rotation #(0 180 0))))
    )")};
    ASSERT_TRUE(result) << format_diagnostics(result.error());
    EXPECT_EQ(result->metadata().id, LevelId{"player-level"});
    EXPECT_EQ(result->metadata().title, "Player Level");
    EXPECT_EQ(result->metadata().par_time_seconds, 75.5f);
    EXPECT_EQ(result->player_entity_id(), EntityId{"player"});
    EXPECT_EQ(result->entity(EntityId{"player"}).position, (Vector3f{100., 200., 300.}));
    EXPECT_EQ(result->entity(EntityId{"player"}).rotation, (Rotator3d{0., 45., 0.}));
    ASSERT_EQ(result->logic().rules[0].effects[0].kind(), EffectKind::Win);
    EXPECT_EQ(result->logic().payloads.wins[result->logic().rules[0].effects[0].index()].team,
              Team::Blue);
}

TEST(S7LevelDefinition, DecodesPlayerlessCameraDefinition) {
    auto const result{ioj::levels::authoring::tests::read_test_level(valid_camera_level)};
    ASSERT_TRUE(result) << format_diagnostics(result.error());
    EXPECT_TRUE(result->player_entity_id().empty());
    EXPECT_FALSE(result->metadata().par_time_seconds);
    std::optional<LevelCameraDefinition> expected{
        LevelCameraDefinition{.offset_direction = {-1., -1., .5}, .distance = 10000.}};
    expected->target_entity_ids.push_back(EntityId{"blue-capital"});
    expected->target_entity_ids.push_back(EntityId{"red-capital"});
    EXPECT_PRED_FORMAT2(ioj::testing::structurally_equal, expected, result->camera());
    auto const defaults{tests::load_settings()};
    ASSERT_TRUE(defaults) << format_diagnostics(defaults.error());
    EXPECT_PRED_FORMAT2(ioj::testing::structurally_equal, *defaults, result->settings());
}

TEST(S7LevelDefinition, LexicalHandlesPreserveSharingAndLatchedRace) {
    auto const result{ioj::levels::authoring::tests::read_test_level(R"(
      (level :settings game-settings :id 'race :title "Race" :player 'player
        :entities (list (entity :id 'player :archetype 'player-fighter :team 'blue :position #(0 0 0)))
        :logic (logic
          (let* ((deadline (timer))
                 (expired (timer-elapsed deadline))
                 (alive (not-of (entity-destroyed 'player)))
                 (race (latch :when expired :value alive)))
            (initially (start-timer deadline 30))
            (on :when (all-of expired (latched-true race)) :do (win 'blue))
            (on :when (latched-false race) :do (win 'red))))))")};
    ASSERT_TRUE(result) << format_diagnostics(result.error());
    auto const& logic{result->logic()};
    EXPECT_EQ(logic.timer_count, 1);
    ASSERT_EQ(logic.expressions.size(), 6);
    ASSERT_EQ(logic.latches.size(), 1);
    EXPECT_EQ(logic.latches[0].when, 0);
    EXPECT_EQ(logic.latches[0].value, 2);
    ASSERT_EQ(logic.expressions[4].kind(), ExprKind::All);
    EXPECT_EQ(logic.payloads.all[logic.expressions[4].index()].children,
              (std::vector<ExprIndex>{0, 3}));
    ASSERT_EQ(logic.rules.size(), 2);
    ASSERT_EQ(logic.rules[0].effects[0].kind(), EffectKind::Win);
    EXPECT_EQ(logic.payloads.wins[logic.rules[0].effects[0].index()].team, Team::Blue);
    ASSERT_EQ(logic.rules[1].effects[0].kind(), EffectKind::Win);
    EXPECT_EQ(logic.payloads.wins[logic.rules[1].effects[0].index()].team, Team::Red);
}

TEST(S7LevelDefinition, DecodesDeclarativeUnlockCriteria) {
    std::string source{scheduled_level};
    source.insert(source.size() - 2,
                  " :unlock (list (level-completed 'first-level) (level-completed 'second-level))");
    auto const result{ioj::levels::authoring::tests::read_test_level(source)};
    ASSERT_TRUE(result) << format_diagnostics(result.error());
    std::array const expected{LevelId{"first-level"}, LevelId{"second-level"}};
    EXPECT_TRUE(std::ranges::equal(result->unlock_level_ids(), expected));
}
}
