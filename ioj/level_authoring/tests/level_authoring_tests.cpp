#include "module_fixture.h"
#include "settings_diff.h" // IWYU pragma: keep
#include <ioj/constrained_numbers.h>
#include <ioj/file_manager.h>
#include <ioj/files.h>
#include <ioj/gfx/starfield_settings.h>
#include <ioj/levels/authoring/definition_catalog.h>
#include <ioj/levels/authoring/game_configuration.h>
#include <ioj/levels/authoring/level_definition_writer.h>
#include <ioj/levels/authoring/level_inputs.h>
#include <ioj/levels/authoring/level_inputs_reader.h> // IWYU pragma: keep
#include <ioj/levels/authoring/level_parser.h>
#include <ioj/levels/campaign_definition.h>
#include <ioj/levels/entity_archetype.h>
#include <ioj/levels/entity_spawn_definition.h>
#include <ioj/levels/identifiers.h>
#include <ioj/levels/level_camera_definition.h>
#include <ioj/levels/level_catalog_category.h>
#include <ioj/levels/level_definition.h>
#include <ioj/levels/level_definition_components.h>
#include <ioj/levels/logic_payloads.h>
#include <ioj/levels/team.h>
#include <ioj/paths.h>
#include <ioj/s7/interpreter.h>
#include <ioj/s7/reader.h>
#include <ioj/s7/sources.h>
#include <ioj/settings/game_graphics_preset.h>
#include <ioj/settings/game_setting.h>
#include <ioj/settings/game_settings.h>
#include <ioj/settings/game_settings_state.h>
#include <ioj/settings/game_window_mode.h>
#include <ioj/settings/launch_display_mode.h>
#include <ioj/settings/player_settings.h>
#include <ioj/settings/screen_resolution.h>
#include <ioj/settings/setting_control_kind.h>
#include <ioj/settings/settings.h>
#include <ioj/settings/window_display_settings.h>
#include <ioj/testing/files.h>
#include <ioj/testing/flight_bindings.h>
#include <ioj/testing/structural_diff.h>
#include <ioj/vector.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <format>
#include <initializer_list>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace ioj::levels::authoring::tests {
using ioj::testing::structurally_equal;
using ioj::testing::write_files;
namespace {
auto module_source(std::string_view name, std::string_view value) -> std::string {
    std::string imports;
    if (name == "game-settings") {
        imports = settings_imports;
    } else if (name == "level-definition") {
        imports = level_imports;
    } else if (name == "catalog" || name == "campaign") {
        imports = std::format("(import \"Libraries/constructors.scm\" ({0} make-{0}))\n", name);
    }
    return std::format("{0}(export {1})\n(define {1} {2})\n", imports, name, value);
}
auto make_campaign(CampaignId id, std::string title, std::initializer_list<LevelId> levels)
    -> CampaignDefinition {
    CampaignDefinition campaign{std::move(id), std::move(title)};
    campaign.level_ids.push_back(levels);
    return campaign;
}

auto make_level(std::string id, std::initializer_list<LevelId> unlocks = {})
    -> LevelDefinitionComponents {
    LevelDefinitionComponents result{
        .metadata = {.id = LevelId{std::move(id)}, .title = "Test Level"},
        .player_entity_id = EntityId{"player"},
    };
    result.unlock_level_ids.push_back(unlocks);
    result.entities.push_back({.id = EntityId{"player"},
                               .archetype = EntityArchetype::PlayerFighter,
                               .team = Team::Blue});
    return result;
}
auto checked_level(std::string id, std::initializer_list<LevelId> unlocks = {}) -> LevelDefinition {
    return LevelDefinition::make(make_level(std::move(id), unlocks));
}
auto minimal_source() -> std::string {
    return R"((level :settings game-settings :id 'test :title "Test" :player 'player
      :entities (list (entity :id 'player :archetype 'player-fighter :team 'blue
        :position #(0 0 0) :rotation #(0 0 0)))))";
}

auto add_source(s7::S7Sources& sources, std::string_view path) -> s7::S7FileIndex {
    return sources.insert(sources.files().register_path(path), {});
}
}

static_assert(!std::is_convertible_v<LevelId, CampaignId>);
static_assert(!std::is_convertible_v<EntityId, Team>);
static_assert(!std::is_convertible_v<std::string, LevelId>);
static_assert(!std::is_default_constructible_v<LevelDefinition>);
static_assert(std::is_same_v<decltype(std::declval<LevelDefinition&>().entities()),
                             std::span<EntitySpawnDefinition const>>);

TEST(IojSettings, ApplySavesAllEditsAndPreservesOverriddenDisplay) {
    s7::S7Sources sources;
    TemporaryLevelDirectory directory;
    FrameArray<char> path_buffer;
    auto const path{paths::join(directory.path(), "Config/preferences.scm", path_buffer)};
    auto& files{sources.files()};
    auto const preferences{files.register_path(path)};
    ScreenResolution const desktop{2560, 1440};
    auto config{read_user_settings(sources, IOJ_LEVEL_SCRIPTS, preferences, desktop)};

    auto saved{config.applied};
    saved.video.window_mode = GameWindowMode::Borderless;
    saved.video.resolution = {960, 540};
    save_user_settings(files, preferences, saved, config.defaults);

    PlayerSettings first;
    PlayerSettings second;
    first.load(sources, IOJ_LEVEL_SCRIPTS, preferences, desktop, LaunchDisplayMode::Windowed);
    second.load(sources, IOJ_LEVEL_SCRIPTS, preferences, desktop, std::nullopt);
    first.set_running_display({GameWindowMode::Windowed, {800, 500}});
    EXPECT_EQ(first.applied().video.window_mode, GameWindowMode::Windowed);
    EXPECT_EQ(first.applied().video.resolution, (ScreenResolution{800, 500}));
    EXPECT_EQ(second.launch_display_mode(), LaunchDisplayMode::Borderless);

    auto edited{first.applied()};
    edited.audio.master_volume = saved.audio.master_volume == 0.25f ? 0.75f : 0.25f;
    auto const before{first.applied()};
    edited.video.vsync = !saved.video.vsync;
    auto const mapping{FlightMapping::FlightBoostKeyboardMouse};
    edited.controls.bindings[mapping] =
        saved.controls.bindings[mapping] == PhysicalKey::B ? PhysicalKey::Unbound : PhysicalKey::B;

    FrameArray<char> backup_buffer;
    auto const backup{paths::join(directory.path(), "previous.scm", backup_buffer)};
    ASSERT_TRUE(MoveFileA(path.data(), backup.data()));
    ASSERT_TRUE(files.create_directory(preferences));
    first.save_and_apply(files, preferences, before);
    EXPECT_DEATH(static_cast<void>(first.save_and_apply(files, preferences, edited)), "");
    EXPECT_EQ(first.applied(), before);
    ASSERT_TRUE(files.remove_tree(preferences));
    ASSERT_TRUE(MoveFileA(backup.data(), path.data()));

    first.save_and_apply(files, preferences, edited);
    EXPECT_EQ(first.applied(), edited);
    EXPECT_EQ(second.applied(), saved);
    saved.audio = edited.audio;
    saved.video.vsync = edited.video.vsync;
    saved.controls = edited.controls;
    auto persisted{read_user_settings(sources, IOJ_LEVEL_SCRIPTS, preferences, desktop)};
    EXPECT_EQ(persisted.applied, saved);
}

TEST(IojSettings, ReboundClearedAndResetKeysSurviveReload) {
    s7::S7Sources sources;
    TemporaryLevelDirectory directory;
    FrameArray<char> path_buffer;
    auto const path{paths::join(directory.path(), "Config/preferences.scm", path_buffer)};
    auto& files{sources.files()};
    auto const preferences{files.register_path(path)};
    ScreenResolution const desktop{1920, 1080};
    PlayerSettings settings;
    settings.load(sources, IOJ_LEVEL_SCRIPTS, preferences, desktop, LaunchDisplayMode::Windowed);
    auto edited{settings.applied()};
    ioj::testing::set_bindings(edited.controls.bindings,
                               {
                                   {FlightMapping::FlightBoostKeyboardMouse, PhysicalKey::B},
                                   {FlightMapping::FlightFirePrimaryGamepad, PhysicalKey::Unbound},
                               });
    settings.save_and_apply(files, preferences, edited);
    auto loaded{read_user_settings(sources, IOJ_LEVEL_SCRIPTS, preferences, desktop)};
    EXPECT_EQ(loaded.applied.controls.bindings, edited.controls.bindings);

    edited.controls.bindings = settings.defaults().controls.bindings;
    settings.save_and_apply(files, preferences, edited);
    loaded = read_user_settings(sources, IOJ_LEVEL_SCRIPTS, preferences, desktop);
    EXPECT_EQ(loaded.applied.controls.bindings, edited.controls.bindings);
}

TEST(IojSettings, PersonalPreferencesRoundTripEveryEditableScalar) {
    s7::S7Sources sources;
    TemporaryLevelDirectory directory;
    std::string_view const scripts{IOJ_LEVEL_SCRIPTS};
    FrameArray<char> path_buffer;
    auto const path{paths::join(directory.path(), "Settings/preferences.scm", path_buffer)};
    auto& files{sources.files()};
    auto const preferences{files.register_path(path)};
    ScreenResolution const desktop{2560, 1440};
    auto const config{read_user_settings(sources, scripts, preferences, desktop)};
    ASSERT_EQ(config.applied, config.defaults);
    EXPECT_EQ(config.defaults.video.resolution, desktop);
    static_cast<void>(read_application_settings(sources, scripts));

    auto changed{config.defaults};
    for (auto const& descriptor : game_setting_descriptors()) {
        if (descriptor.id == GameSetting::OverallQuality) {
            continue;
        }

        SCOPED_TRACE(descriptor.label);
        visit_game_setting(
            descriptor.id,
            [&]<typename T>(T original) {
                auto replacement{original};
                if constexpr (std::same_as<T, bool>) {
                    replacement = !original;
                } else if constexpr (std::same_as<T, ScreenResolution>) {
                    replacement = {1280, 720};
                } else if constexpr (std::same_as<T, GameWindowMode>) {
                    replacement = original == GameWindowMode::Windowed ? GameWindowMode::Borderless
                                                                       : GameWindowMode::Windowed;
                } else {
                    if (descriptor.control_kind == SettingControlKind::Choice) {
                        auto const choices{game_setting_choices<T>(descriptor.options_provider)};
                        auto const alternative{std::ranges::find_if(
                            choices, [&](auto const& option) { return option.value != original; })};
                        ASSERT_NE(alternative, choices.end());
                        replacement = alternative->value;
                    } else if constexpr (std::same_as<T, float>) {
                        replacement =
                            static_cast<float>(original == descriptor.minimum ? descriptor.maximum
                                                                              : descriptor.minimum);
                    }
                }

                ASSERT_NE(original, replacement);
                ASSERT_TRUE(set_game_setting_value(changed, descriptor.id, replacement));
            },
            changed);
    }

    save_user_settings(files, preferences, changed, config.defaults);
    auto const loaded{read_user_settings(sources, scripts, preferences, desktop)};
    EXPECT_EQ(loaded.applied, changed);
    save_user_settings(files, preferences, config.defaults, config.defaults);
    EXPECT_EQ(read_user_settings(sources, scripts, preferences, desktop).applied, config.defaults);
}

TEST(IojSettings, HandEditedPreferencesSurviveUnrealSavedRemovalAndRejectInvalidValues) {
    s7::S7Sources sources;
    TemporaryLevelDirectory directory;
    FrameArray<char> path_buffer;
    auto const path{paths::join(directory.path(), "Settings/preferences.scm", path_buffer)};
    auto& files{sources.files()};
    auto const preferences{files.register_path(path)};
    FrameArray<char> ini_buffer;
    auto const ini{paths::join(directory.path(), "Saved/Config/GameUserSettings.ini", ini_buffer)};
    ASSERT_TRUE(files.create_directories(files.register_path(paths::parent(path))));
    ASSERT_TRUE(files.create_directories(files.register_path(paths::parent(ini))));
    auto const personal_source{[](std::string_view overrides) {
        return std::format(
            "(import \"Libraries/records.scm\" copy-with)\n"
            "(import \"Settings/user-defaults.scm\" (preferences base))\n"
            "(export preferences)\n(define preferences (copy-with base (:controls ({}))))",
            overrides);
    }};
    ASSERT_TRUE(write_files({{path, personal_source(":mouse-turn-sensitivity 2")},
                             {ini, "[GameUserSettings]\nMouseTurnSensitivity=0.5"}}));
    auto read = [&] {
        return read_user_settings(sources, IOJ_LEVEL_SCRIPTS, preferences, {1920, 1080});
    };
    auto const loaded{read()};
    EXPECT_EQ(loaded.applied.controls.mouse_turn_sensitivity, 2.f);
    ASSERT_TRUE(files.remove_tree(files.register_path(paths::parent(paths::parent(ini)))));
    auto const reloaded{read()};
    EXPECT_EQ(reloaded.applied, loaded.applied);

    auto const invalid_source{personal_source(":mouse-turn-sensitivity -1")};
    ASSERT_TRUE(write_files({{path, invalid_source}}));
    EXPECT_DEATH(static_cast<void>(read()), "");
    FrameArray<char> bytes;
    EXPECT_EQ(files.read(preferences, bytes), invalid_source);

    ASSERT_TRUE(write_files(
        {{path,
          personal_source(":bindings (:Flight.Boost.KeyboardMouse 'Gamepad_FaceButton_Bottom)")}}));
    EXPECT_DEATH(static_cast<void>(read()), "");
}

TEST(IojSettings, SavedPreferencesInheritNewDefaultsUntilOverridden) {
    s7::S7Sources sources;
    TemporaryLevelDirectory directory;
    FrameArray<char> settings_buffer;
    auto const settings{paths::join(directory.path(), "Settings", settings_buffer)};
    FrameArray<char> defaults_buffer;
    FrameArray<char> path_buffer;
    auto const defaults{paths::join(settings, "user-defaults.scm", defaults_buffer)};
    auto const path{paths::join(settings, "preferences.scm", path_buffer)};
    auto& files{sources.files()};
    auto const preferences{files.register_path(path)};
    auto const read{
        [&] { return read_user_settings(sources, directory.path(), preferences, {1920, 1080}); }};
    auto const initial{read()};
    auto personal{initial.applied};
    personal.controls.mouse_turn_sensitivity = 2.f;
    personal.controls.bindings[FlightMapping::FlightBoostKeyboardMouse] = PhysicalKey::B;
    auto const invert_pitch{!initial.defaults.controls.invert_mouse_pitch};
    personal.controls.invert_mouse_pitch = invert_pitch;
    save_user_settings(files, preferences, personal, initial.defaults);
    FrameArray<char> bytes;
    auto const saved_source{files.read(preferences, bytes)};
    ASSERT_TRUE(saved_source);
    EXPECT_TRUE(saved_source->contains(":invert-mouse-pitch"));
    EXPECT_FALSE(saved_source->contains(":invert-mouse-yaw"));
    EXPECT_FALSE(saved_source->contains(":bit-options"));

    FrameArray<char> original;
    ASSERT_TRUE(MoveFileA(defaults.data(), paths::join(settings, "original.scm", original).data()));
    ASSERT_TRUE(write_files({{defaults, R"(
      (import "Libraries/records.scm" copy-with)
      (import "Settings/original.scm" (preferences base))
      (export preferences)
      (define preferences (copy-with base
        (:audio (:music-volume 0.375))
        (:controls (:mouse-turn-sensitivity 1) (:invert-mouse-yaw #t)
                   (:bindings (:Flight.Boost.KeyboardMouse 'G) (:Flight.Brake.KeyboardMouse 'H))))))"}}));
    auto const updated{read()};
    EXPECT_EQ(updated.applied.audio.music_volume, 0.375f);
    EXPECT_EQ(updated.applied.controls.bindings[FlightMapping::FlightBoostKeyboardMouse],
              PhysicalKey::B);
    EXPECT_EQ(updated.applied.controls.bindings[FlightMapping::FlightBrakeKeyboardMouse],
              PhysicalKey::H);
    EXPECT_EQ(updated.applied.controls.mouse_turn_sensitivity, 2.f);
    EXPECT_EQ(updated.applied.controls.invert_mouse_pitch, invert_pitch);
    EXPECT_TRUE(updated.applied.controls.invert_mouse_yaw);
    save_user_settings(files, preferences, updated.defaults, updated.defaults);
    auto const reset_source{files.read(preferences, bytes)};
    ASSERT_TRUE(reset_source);
    EXPECT_EQ(reset_source->find(":mouse-turn-sensitivity"), std::string::npos);
    auto const reset{read()};
    EXPECT_EQ(reset.applied, updated.defaults);
}

TEST(IojSettings, DerivesStarfieldBindingsAfterNestedOverride) {
    TemporaryLevelDirectory directory;
    FrameArray<char> path_buffer;
    auto const path{paths::join(directory.path(), "settings.scm", path_buffer)};
    ASSERT_TRUE(write_files({{path, module_source("game-settings", R"((copy-with
      (copy-with base (:starfield
        (:generation (:star-count 42) (:random-seed -7))
        (:star (:scale 2) (:size-multiplier 3) (:global-brightness 4)
               (:colour-variation-strength 5) (:parallax-strength 6))
        (:galactic-band (:strength 7) (:width-degrees 8))
        (:stellar-cluster (:strength 9) (:width-degrees 10))
        (:dust-lane (:strength 11) (:width-degrees 12) (:irregularity 13))
        (:bright-star (:fraction 14) (:size-multiplier 15)
                      (:brightness-multiplier 16) (:shape-strength 17))
        (:twinkle (:strength 18) (:speed 19))
        (:galactic-haze (:strength 20) (:width-degrees 21))
        (:galactic-core (:strength 22) (:width-degrees 23))
        (:nebular-knot (:strength 24) (:size-degrees 25))))
      (:starfield (:star (:scale 1)))))")}}));
    auto const result{load_settings(path)};
    starfield::StarfieldSettings const expected{
        .generation = {42, -7},
        .star = {starfield::StarfieldSettings{}.star.scale, 3, 4, 5, 6},
        .galactic_band = {7, 8},
        .stellar_cluster = {9, 10},
        .dust_lane = {11, 12, 13},
        .bright_star = {14, 15, 16, 17},
        .twinkle = {18, 19},
        .galactic_haze = {20, 21},
        .galactic_core = {22, 23},
        .nebular_knot = {24, 25}};
    EXPECT_PRED_FORMAT2(structurally_equal, expected, result.starfield);
}

TEST(IojSettings, DecodesPresentationLayersIntoExistingNativeValues) {
    auto loaded_settings{load_settings()};
    auto& initial{loaded_settings};
    initial.presentation.entity_overlay.maximum_range = 4000;
    auto const source{read_test_settings(R"(
      (copy-with base (:presentation
        (:player-ship (:boost-effect-colour-intensity 75))
        (:entity-overlay (:maximum-range 4000) (:bar-size-pixels #(32 6))
          (:inset-pixels 0.5) (:maximum-inset-height-ratio 0.3)
          (:soft-target (:opacity 0.5) (:pulse-duration 0.3)))
        (:fighter-debug-locations #t))))")};
    auto& expected{initial};
    auto& presentation{expected.presentation};
    presentation.player_ship.boost_effect_colour_intensity = 75;
    presentation.entity_overlay.bar_size_pixels = {32, 6};
    presentation.entity_overlay.inset_pixels = 0.5f;
    presentation.entity_overlay.maximum_inset_height_ratio = 0.3f;
    presentation.entity_overlay.soft_target.opacity = 0.5f;
    presentation.entity_overlay.soft_target.pulse_duration = ioj::NonNegativeFinite<float>{0.3f};
    presentation.fighter_debug_locations = true;
    EXPECT_PRED_FORMAT2(structurally_equal, expected, source);
}

TEST(IojSettings, RequiresExplicitImportsAndCompleteSettings) {
    s7::S7Sources sources;
    ModuleFixture missing{"value", "(catalog)"};
    EXPECT_DEATH(
        static_cast<void>(read_script_file(sources, missing.path(), IOJ_LEVEL_SCRIPTS, "value")),
        "");
    EXPECT_DEATH(static_cast<void>(read_test_level(R"((level :id 'missing :title "Missing"))")),
                 "");
    ModuleFixture incomplete{
        "value", "(settings)", R"((import "Libraries/constructors.scm" settings))"};
    EXPECT_DEATH(
        static_cast<void>(read_script_file(sources, incomplete.path(), IOJ_LEVEL_SCRIPTS, "value")),
        "");
}

TEST(IojSettings, RejectsInvalidPresentationSettings) {
    for (auto value : {"3",
                       "#f",
                       "'(1 2)",
                       "'( :entity-overlay )",
                       "(:entity-overlay (:unknown 3))",
                       "(:entity-overlay (:maximum-range #t))",
                       "(:entity-overlay (:maximum-range 1) (:maximum-range 2))",
                       "(:gpu-sparks (:capacity 1.5))",
                       "(:laser-projectiles (:impact-sparks (:speed (:min -1))))",
                       "(:turrets (:debug-status-text-offset #(1 2 1e100)))",
                       "(:entity-overlay (:bar-size-pixels #(1 +inf.0)))"}) {
        SCOPED_TRACE(value);
        EXPECT_DEATH(read_test_settings(std::format("(copy-with base (:presentation {}))", value)),
                     "");
    }
}

TEST(IojSettings, RejectsMalformedStarfieldRecordsAndInvalidEffectiveValues) {
    TemporaryLevelDirectory directory;
    FrameArray<char> path_buffer;
    auto const path{paths::join(directory.path(), "settings.scm", path_buffer)};
    for (auto source :
         {"(copy-with base (:starfield (:star (:missing 1))))",
          "(copy-with base (:starfield (:star (:scale 1e100))))",
          "(copy-with base (:starfield (:star (:scale 0))))",
          "(copy-with base (:starfield (:star (:scale 1) (:scale 2))))",
          "(copy-with base (:starfield (:star (:scale 1 2))))",
          "(copy-with base (:starfield (:star (twinkle-settings :strength 1 :speed 1))))",
          "(copy-with base (:starfield (:star (:global-brightness +inf.0))))",
          "(copy-with base (:starfield (:generation (:star-count 0))))",
          "(copy-with base (:starfield (:generation (:star-count 1000001))))",
          "(copy-with base (:starfield (:bright-star (:size-multiplier -1))))",
          "(copy-with base (:starfield (:galactic-band (:width-degrees 91))))",
          "(copy-with base (:starfield (:nebular-knot (:size-degrees 0))))"}) {
        SCOPED_TRACE(source);
        ASSERT_TRUE(write_files({{path, module_source("game-settings", source)}}));
        EXPECT_DEATH(static_cast<void>(load_settings(path)), "");
    }
}

TEST(IojLevelDefinition, VerifiesComponentsBeforeConstructionAndOwnsThem) {
    auto components{make_level("owned")};
    auto level{LevelDefinition::make(std::move(components))};

    components = make_level("owned");
    components.metadata.title.clear();
    components.entities.clear();
    EXPECT_DEATH(static_cast<void>(LevelDefinition::make(std::move(components))), "");
    EXPECT_EQ(level.metadata().title, "Test Level");
    EXPECT_EQ(level.entities().size(), 1u);
}

TEST(IojLevelAuthoringReader, IntegerFieldsRequireExactInt32Values) {
    auto const read{[](std::string_view const value) {
        return read_test_level(std::format(
            R"((level :settings game-settings :id 'integer :title "Integer" :player 'player
              :entities (list (entity :id 'player :archetype 'player-fighter :team 'blue
                :position #(0 0 0) :health {}))))",
            value));
    }};

    auto const valid{read("2147483647.0")};
    EXPECT_EQ(valid.entities()[0].health->get().value(), std::numeric_limits<std::int32_t>::max());

    EXPECT_DEATH(static_cast<void>(read("2147483648")), "");
}

TEST(IojLevelAuthoringReader, GeneratedRecordsComposeWithLogicAndSettings) {
    auto const level{read_test_level(R"(
      (let ((distance (* 2 500)))
        (level :id 'generated-records :title "Generated records"
          :camera (camera :target-entity-ids '(capital) :distance distance :offset-direction #(-1 0 1))
          :entities (list (entity :id 'capital :archetype 'capital-ship :team 'blue :position #(0 0 0)))
          :settings (copy-with game-settings
            (:collision-grid (:cell-size #(5000 5000 5000)))
            (:fighters (:speed 2000)))
          :logic (logic
            (define delay (timer))
            (initially (start-timer delay 1))
            (on :when (timer-elapsed delay) :do (list (change-points 'red -3) (win 'blue)))))))")};
    std::optional<LevelCameraDefinition> camera{
        LevelCameraDefinition{.offset_direction = {-1, 0, 1}, .distance = 1000}};
    camera->target_entity_ids.push_back(EntityId{"capital"});
    auto loaded_settings{load_settings()};
    auto& expected{loaded_settings};
    expected.fighters.speed = 2000;
    expected.collision_grid.cell_size = {5000, 5000, 5000};
    EXPECT_PRED_FORMAT2(structurally_equal, camera, level.camera());
    EXPECT_PRED_FORMAT2(structurally_equal, expected, level.settings());
    ASSERT_EQ(level.logic().rules.size(), 1u);
    auto const& effects{level.logic().rules[0].effects};
    ASSERT_EQ(effects.size(), 2u);
    ASSERT_EQ(effects[0].kind(), EffectKind::ChangePoints);
    EXPECT_EQ(level.logic().payloads.points_changes[effects[0].index()],
              (ChangePointsEffect{Team::Red, -3}));
    ASSERT_EQ(effects[1].kind(), EffectKind::Win);
    EXPECT_EQ(level.logic().payloads.wins[effects[1].index()].team, Team::Blue);
}

TEST(IojLevelAuthoringReader, ValidatesSharedSettingsAtLevelInput) {
    auto const ast{read_test_value(R"((level :id 'sky :title "Sky"
        :settings (copy-with game-settings (:starfield (:star (:scale 0))))))")};
    EXPECT_DEATH(static_cast<void>(read_level_input(ast, ast.root)), "");
}

TEST(IojLevelAuthoringReader, DecodesGraphInputsBeforeResolvingReferences) {
    auto const ast{read_test_value(R"((level :settings game-settings :id 'typed :title "Typed"
      :entities (list (entity :archetype 'capital-ship :team 'blue :position #(1 2 3)))
      :logic (logic (on :when (entity-destroyed 'missing) :do (win 'blue)))))")};
    auto const input{s7::read<LevelInput>(ast, ast.root)};
    ASSERT_EQ(input.logic.expressions[0].kind(), ExprKind::EntityDestroyed);
    EXPECT_EQ(input.logic.payloads.destroyed[input.logic.expressions[0].index()].entity,
              EntityId{"missing"});
    EXPECT_DEATH(static_cast<void>(parse_level(ast, ast.root)), "");
}

TEST(IojLevelAuthoringReader, FloatFieldsRequireRepresentableValues) {
    auto const read{[](std::string_view value) {
        return read_test_level(std::format(R"(
          (level :settings game-settings :id 'floats :title "Floats" :player 'player
            :entities (list
              (entity :id 'player :archetype 'player-fighter :team 'blue :position #(0 0 0))
              (entity :id 'capital :archetype 'capital-ship :team 'blue :position #(100 0 0)
                      :initial-spawn-delay {}))))",
                                           value));
    }};

    auto const valid{read("0.5")};
    EXPECT_EQ(valid.entities()[1].initial_spawn_delay, 0.5f);
    EXPECT_DEATH(static_cast<void>(read("1e100")), "");
}

TEST(IojLevelAuthoringReader, RejectsInvalidLogicNumbersAndReferences) {
    for (auto logic : {
             "(logic (define delay (timer)) (initially (start-timer delay -1)))",
             "(logic (entity-reached-position 'player #(0 +inf.0 0) 1))",
             "(logic (entity-reached-position 'player #(0 0 0) -1))",
             "(logic (all-of) (entity-destroyed 'missing))",
             "(logic (define t (timer)) (on :when (all-of) :do (stop)) "
             "(on :when (all-of) :do (list (win 'blue) (start-timer t -1))))",
             "(logic (spawn-group 'reserves '(player missing)))",
             "#(:logic (#(:all-of ()) #(:any-of (0 bad))) () 0 () () ())",
             "#(:logic (#(:all-of ()) #(:any-of (0 99))) () 0 () () ())",
             "#(:logic (#(:all-of ())) ((0 bad)) 0 () () ())",
             "#(:logic (#(:all-of ())) ((0 99)) 0 () () ())",
             "#(:logic (#(:all-of ())) () 0 () () ((0 ()) (bad ())))",
             "#(:logic (#(:all-of ())) () 0 () () ((0 ()) (99 ())))",
             "#(:logic (#(:all-of ())) () 0 () () ((0 (#(:stop) #(:start-timer 99 1)))))",
         }) {
        SCOPED_TRACE(logic);
        auto source{minimal_source()};
        source.insert(source.size() - 1, std::format(" :logic {}", logic));
        EXPECT_DEATH(read_test_level(source), "");
    }
}

TEST(IojLevelAuthoringReader, RejectsCombinationalCyclesAndAuthoredLatchFeedback) {
    for (auto logic : {
             "#(:logic (#(:all-of (1)) #(:not-of (0))) () 0 () () ())",
             "#(:logic (#(:latched-true 0)) ((0 0)) 0 () () ())",
             "#(:logic (#(:not-of ())) () 0 () () ())",
         }) {
        SCOPED_TRACE(logic);
        auto source{minimal_source()};
        source.insert(source.size() - 1, std::format(" :logic {}", logic));
        EXPECT_DEATH(read_test_level(source), "");
    }
}

TEST(IojLevelAuthoringReader, ReadsFileWithRootRelativeLibrary) {
    TemporaryLevelDirectory directory;
    auto source{minimal_source()};
    source.replace(source.find("\"Test\""), 6, "benchmark-title");
    FrameArray<char> path_buffer;
    auto const path{paths::join(directory.path(), "Level/Level.scm", path_buffer)};
    FrameArray<char> metadata_buffer;
    auto const metadata{paths::join(directory.path(), "Libraries/metadata.scm", metadata_buffer)};
    auto& files{directory.files()};
    ASSERT_TRUE(files.create_directory(files.register_path(paths::parent(path))));
    ASSERT_TRUE(write_files({
        {metadata, module_source("benchmark-title", "\"Loaded From Library\"")},
        {path,
         "(import \"Libraries/metadata.scm\" benchmark-title)\n" +
             module_source("level-definition", source)},
    }));
    auto const result{load_level(std::nullopt, path)};
    EXPECT_EQ(result.metadata().title, "Loaded From Library");

    FrameArray<char> nested_buffer;
    auto const nested{paths::join(directory.path(), "Libraries/level.scm", nested_buffer)};
    ASSERT_TRUE(CopyFileA(path.data(), nested.data(), TRUE));
    auto const draft{module_source("benchmark-title", "\"Draft Title\"")};
    s7::ModuleInput module{metadata, draft};
    auto preview{load_level(directory.path(), nested, &module)};
    EXPECT_TRUE(module.imported);
    EXPECT_EQ(preview.metadata().title, "Draft Title");
    auto saved{load_level(directory.path(), nested)};
    EXPECT_EQ(saved.metadata().title, "Loaded From Library");

    module.path = path;
    auto standalone{load_level(directory.path(), nested, &module)};
    EXPECT_FALSE(module.imported);
    EXPECT_EQ(standalone.metadata().title, "Loaded From Library");
}
TEST(IojLevelAuthoringReader, RootControlsImportsAndRejectsInvalidEntries) {
    s7::S7Sources sources;
    TemporaryLevelDirectory directory;
    auto const root{directory.path()};
    std::array<FrameArray<char>, 7> names;
    auto const metadata_path{paths::join(root, "metadata.scm", names[0])};
    auto const broken_path{paths::join(root, "broken.scm", names[1])};
    auto const campaign_path{paths::join(root, "campaign.scm", names[2])};
    auto const catalog_path{paths::join(root, "catalog.scm", names[3])};

    auto loaded_settings{load_settings()};
    auto& base{loaded_settings};
    base.fighters.speed = 7300.f;
    base.collision_grid.cell_size = {1e8f, 1e8f, 1e8f};
    auto source{minimal_source()};
    source.replace(source.find("\"Test\""), 6, "shared-title");
    source.replace(
        source.find("game-settings"), 13, R"((copy-with game-settings (:fighters (:speed 7300))
        (:collision-grid (:cell-size #(100000000 100000000 100000000)) (:level-size #(2000000000 2000000000 2000000000)))))");
    auto const title_import{R"((import "metadata.scm" (title shared-title)))"};
    auto const level{title_import + module_source("level-definition", source)};
    ASSERT_TRUE(write_files({
        {metadata_path, module_source("title", "\"Shared\"")},
        {paths::join(root, "first.scm", names[4]), level},
        {paths::join(root, "second.scm", names[5]),
         title_import +
             module_source("level-definition", "(copy-with " + source + " (:id 'second))")},
        {broken_path, "(undefined-function)"},
        {paths::join(root, "ignored.scm", names[6]), "(error 'ignored \"Must not be loaded\")"},
        {campaign_path,
         title_import +
             module_source("campaign",
                           "(make-campaign :id 'shared :title shared-title :level-ids '(test))")},
        {catalog_path,
         module_source("catalog",
                       R"((make-catalog :levels '("first.scm" "second.scm")
          :campaigns '("campaign.scm")))")},
    }));
    auto const catalog{read_root_file(sources, catalog_path)};
    auto const& levels{catalog.levels};
    auto const& entries{levels.entries};
    ASSERT_EQ(entries.size(), 2u);
    ASSERT_EQ(levels.definitions.size(), 2u);
    auto const captured{sources.size()};
    static_cast<void>(sources.insert(sources.files().register_path(metadata_path),
                                     module_source("title", "\"Shared\"")));
    EXPECT_EQ(sources.size(), captured);
    EXPECT_EQ(sources.source(entries[0].source), level);
    EXPECT_EQ(levels.definitions[entries[0].index].metadata().title, "Shared");
    EXPECT_EQ(levels.definitions[entries[1].index].metadata().title, "Shared");
    auto& expected_settings{base};
    expected_settings.collision_grid.level_size = {2e9f, 2e9f, 2e9f};
    EXPECT_PRED_FORMAT2(
        structurally_equal, expected_settings, levels.definitions[entries[0].index].settings());
    EXPECT_PRED_FORMAT2(
        structurally_equal, expected_settings, levels.definitions[entries[1].index].settings());

    ASSERT_EQ(catalog.campaigns.entries.size(), 1u);
    auto const& campaign{catalog.campaigns.entries[0]};
    EXPECT_EQ(sources.path(campaign.source), campaign_path);
    auto const expected{make_campaign(CampaignId{"shared"}, "Shared", {LevelId{"test"}})};
    EXPECT_PRED_FORMAT2(
        structurally_equal, expected, catalog.campaigns.definitions[campaign.index]);

    auto const variation_path{paths::join(root, "variation.scm", names[5])};
    ASSERT_TRUE(
        write_files({{variation_path,
                      module_source("catalog", "(make-catalog :levels (list \"second.scm\"))")}}));
    auto const variation{read_root_file(sources, variation_path)};
    ASSERT_EQ(variation.levels.definitions.size(), 1u);
    EXPECT_EQ(variation.levels.definitions[0].metadata().title, "Shared");
    EXPECT_EQ(variation.levels.entries[0].source, entries[1].source);
    for (auto path : {"\"broken.scm\"", "\"../outside.scm\"", "42", "\"missing.scm\""}) {
        SCOPED_TRACE(path);
        ASSERT_TRUE(write_files(
            {{variation_path,
              module_source("catalog", std::format("(make-catalog :levels '({}))", path))}}));
        EXPECT_DEATH(static_cast<void>(read_root_file(sources, variation_path)), "");
    }
}
TEST(IojLevelAuthoringReader, RejectsInvalidRootScripts) {
    s7::S7Sources sources;
    TemporaryLevelDirectory directory;
    FrameArray<char> root_buffer;
    auto const root{paths::join(directory.path(), "catalog.scm", root_buffer)};
    ASSERT_TRUE(write_files({{root, "(undefined-root-function)"}}));
    EXPECT_DEATH(static_cast<void>(read_root_file(sources, root)), "");
    ASSERT_TRUE(write_files(
        {{root, module_source("catalog", "(make-catalog :levels 42 :unexpected #t)")}}));
    EXPECT_DEATH(static_cast<void>(read_root_file(sources, root)), "");
}
TEST(IojLevelAuthoringFiles, ReadsEmptyBinaryAndLargeFilesWithExplicitErrors) {
    TemporaryLevelDirectory directory;
    FrameArray<char> path_buffer;
    auto const path{paths::join(directory.path(), "binary.dat", path_buffer)};
    FrameArray<char> output;
    auto& files{directory.files()};
    auto const binary{files.register_path(path)};
    ASSERT_TRUE(files.write(binary, ""));
    EXPECT_EQ(files.read(binary, output), "");
    std::string bytes(20000, 'x');
    bytes[100] = '\0';
    bytes[8191] = '\r';
    bytes[8192] = '\n';
    ASSERT_TRUE(files.write(binary, bytes));
    auto const padded{std::format("{}-extra", path)};
    EXPECT_EQ(
        files.read(files.register_path(std::string_view{padded}.substr(0, path.size())), output),
        bytes);

    FrameArray<char> missing_buffer;
    auto const destination{paths::join(directory.path(), "missing.dat", missing_buffer)};
    auto const id{files.register_path(destination)};
    auto const missing{files.read(id, output)};
    ASSERT_FALSE(missing);
    EXPECT_EQ(missing.error().operation, "CreateFileA");
    EXPECT_EQ(missing.error().code, ERROR_FILE_NOT_FOUND);

    EXPECT_EQ(files.register_path(destination), id);
    ASSERT_TRUE(files.write(id, "first"));
    EXPECT_EQ(files.read(id, output), "first");
    ASSERT_TRUE(files.write(id, "second"));
    EXPECT_EQ(files.read(id, output, 6), "second");
    auto const limited{files.read(id, output, 5)};
    ASSERT_FALSE(limited);
    EXPECT_EQ(limited.error().code, ERROR_FILE_TOO_LARGE);
}
TEST(IojLevelAuthoringCampaignReader, DecodesAndValidatesCampaignData) {
    auto const result{read_test_campaign(
        R"((campaign :id 'first-campaign :title "First Campaign" :level-ids '(alpha beta)))")};
    auto const expected{make_campaign(
        CampaignId{"first-campaign"}, "First Campaign", {LevelId{"alpha"}, LevelId{"beta"}})};
    EXPECT_PRED_FORMAT2(structurally_equal, expected, result);
    EXPECT_DEATH(static_cast<void>(read_test_campaign(
                     R"((campaign :id 'campaign :title "Duplicate" :level-ids '(alpha alpha)))")),
                 "");
}
TEST(IojLevelAuthoringReader, ParsesClosedVocabulariesWithoutTeamDeclarations) {
    auto source{minimal_source()};
    auto const result{read_test_level(source)};
    EXPECT_EQ(participating_team_count(result), 1u);
    ASSERT_EQ(result.entities().size(), 1u);
    EXPECT_EQ(result.entities().front().team, Team::Blue);
    EXPECT_EQ(result.entities().front().archetype, EntityArchetype::PlayerFighter);
}
TEST(IojLevelAuthoringReader, GeneratesLevelLocalIdsAndDefaultsRotations) {
    auto const source{
        R"((level :settings game-settings :id 'defaults :title "Defaults" :player 'player
      :entities (list
        (entity :id 'player :archetype 'player-fighter :team 'blue :position #(0 0 0))
        (entity :archetype 'capital-ship :team 'red :position #(1 2 3))
        (entity :id 'red-capital-ship-0 :archetype 'capital-ship :team 'red :position #(4 5 6))
        (entity :archetype 'static-turret :team 'red :position #(7 8 9))
        (entity :archetype 'capital-ship :team 'red :position #(10 11 12) :spawn-time-seconds 3)
        (entity :archetype 'static-turret :team 'blue :position #(13 14 15)))))"};
    std::vector<EntityId> const expected{EntityId{"player"},
                                         EntityId{"red-capital-ship-1"},
                                         EntityId{"red-capital-ship-0"},
                                         EntityId{"red-static-turret-0"},
                                         EntityId{"red-capital-ship-2"},
                                         EntityId{"blue-static-turret-0"}};
    auto const result{read_test_level(source)};
    ASSERT_EQ(result.entities().size(), expected.size());
    auto const count{expected.size()};
    for (std::size_t index{}; index < count; ++index) {
        auto const& entity{result.entities()[index]};
        EXPECT_EQ(entity.id, expected[index]);
        EXPECT_DOUBLE_EQ(entity.rotation.pitch, 0.0);
        EXPECT_DOUBLE_EQ(entity.rotation.yaw, 0.0);
        EXPECT_DOUBLE_EQ(entity.rotation.roll, 0.0);
    }
}
TEST(IojLevelAuthoringReader, OptionalPropertiesStillRejectMalformedValuesAndDuplicateIds) {
    for (auto const properties : {":id #f",
                                  ":id 17",
                                  ":id (string->symbol \"\")",
                                  ":id 'player",
                                  ":rotation #f",
                                  ":rotation #(0 0)",
                                  ":rotation #(0 bad 0)",
                                  ":rotation #(0 +inf.0 0)"}) {
        auto const source{std::format(
            R"((level :settings game-settings :id 'invalid :title "Invalid" :player 'player
          :entities (list
            (entity :id 'player :archetype 'player-fighter :team 'blue :position #(0 0 0))
            (entity :archetype 'static-turret :team 'red :position #(1 2 3) {}))))",
            properties)};
        EXPECT_DEATH(static_cast<void>(read_test_level(source)), "") << properties;
    }
}
TEST(IojLevelAuthoringReader, RestartsGeneratedIdsForEachDefinitionInOneRoot) {
    s7::S7Sources sources;
    TemporaryLevelDirectory directory;
    auto const root{directory.path()};
    FrameArray<char> buffer;
    for (auto const name : {"first", "second"}) {
        ASSERT_TRUE(write_files({{paths::join(root, std::format("{}.scm", name), buffer),
                                  module_source("level-definition",
                                                std::format(R"(
          (level :settings game-settings :id '{} :title "Generated" :player 'player
            :entities (list
              (entity :id 'player :archetype 'player-fighter :team 'blue :position #(0 0 0))
              (entity :archetype 'static-turret :team 'red :position #(1 2 3)))))",
                                                            name))}}));
    }

    auto const catalog_path{paths::join(root, "catalog.scm", buffer)};
    ASSERT_TRUE(write_files(
        {{catalog_path,
          module_source("catalog", R"((make-catalog :levels '("first.scm" "second.scm")))")}}));
    auto const catalog{read_root_file(sources, catalog_path)};
    ASSERT_EQ(catalog.levels.definitions.size(), 2u);
    for (auto const& definition : catalog.levels.definitions) {
        ASSERT_EQ(definition.entities().size(), 2u);
        EXPECT_EQ(definition.entities().back().id, EntityId{"red-static-turret-0"});
    }
}
TEST(IojLevelAuthoringReader, MapsPositionsAndConstructsExplicitIdsInScheme) {
    auto const result{
        read_test_level(R"((level :settings game-settings :id 'formation :title "Formation"
      :camera (camera :target-entity-ids '(flagship-0 flagship-1) :distance 1000 :offset-direction #(-1 0 0))
      :entities (append
        (map (lambda (index)
               (entity :id (string->symbol (format #f "flagship-~A" index))
                 :archetype 'capital-ship :team 'blue :position (vector (* index 100) 0 0)))
             '(0 1))
        (map (lambda (position)
               (entity :archetype 'static-turret :team 'red :position position))
             '(#(200 0 0) #(300 10 20))))))")};
    ASSERT_EQ(result.entities().size(), 4u);
    EXPECT_EQ(result.entities()[0].id, EntityId{"flagship-0"});
    EXPECT_EQ(result.entities()[1].id, EntityId{"flagship-1"});
    EXPECT_DOUBLE_EQ(result.entities()[1].position.x(), 100.0);
    EXPECT_EQ(result.entities()[2].id, EntityId{"red-static-turret-0"});
    EXPECT_EQ(result.entities()[3].id, EntityId{"red-static-turret-1"});
    EXPECT_DOUBLE_EQ(result.entities()[3].position.y(), 10.0);
    EXPECT_DOUBLE_EQ(result.entities()[3].position.z(), 20.0);
}
TEST(IojLevelAuthoringReader, DerivesDistinctTeamsIncludingScheduledSpawns) {
    auto definition{make_level("teams")};
    definition.entities.emplace_back(
        EntitySpawnDefinition{.id = EntityId{"reinforcement"},
                              .archetype = EntityArchetype::CapitalShip,
                              .team = Team::Red,
                              .spawn_time_seconds = NonNegativeFinite<double>{10.0}});
    definition.entities.emplace_back(EntitySpawnDefinition{
        .id = EntityId{"ally"}, .archetype = EntityArchetype::CapitalShip, .team = Team::Blue});
    auto const valid{LevelDefinition::make(std::move(definition))};
    EXPECT_EQ(participating_team_count(valid), 2u);
    definition = make_level("teams");
    definition.entities.push_back({.id = EntityId{"ally"},
                                   .archetype = EntityArchetype::CapitalShip,
                                   .team = static_cast<Team>(255)});
    EXPECT_DEATH(static_cast<void>(LevelDefinition::make(std::move(definition))), "");
}
TEST(IojLevelAuthoringReader, RejectsUnknownTeamAndArchetypeIndependently) {
    auto source{minimal_source()};
    source.replace(source.find("'player-fighter"), 15, "'unknown-ship");
    EXPECT_DEATH(read_test_level(source), "");
    source = minimal_source();
    source.replace(source.find(":team 'blue"), 11, ":team 'unknown-team");
    EXPECT_DEATH(read_test_level(source), "");
}
TEST(IojLevelAuthoringReader, RejectsMissingPropertiesOddListsAndWrongTags) {
    for (auto const source :
         {"(level)", "(level :id)", "'(level :id x :title \"X\")", "(level 'id 'x :title \"X\")"}) {
        EXPECT_DEATH(static_cast<void>(read_test_level(source)), "") << source;
    }

    EXPECT_DEATH(static_cast<void>(read_test_campaign("(campaign :id 'x)")), "");
}
TEST(IojLevelAuthoringCollisionGrid, PreservesIndependentOverrides) {
    auto loaded_settings{load_settings()};
    auto& base{loaded_settings};
    base.fighters.speed = 7000.f;
    base.collision_grid.cell_size = {2500.f, 2500.f, 10000.f};
    auto const grid{base.collision_grid};
    for (int mask{}; mask < 4; ++mask) {
        auto& expected{base};
        expected.collision_grid = grid;
        std::string fields;
        if ((mask & 1) != 0) {
            fields += " (:level-size #(20000 20000 20000))";
            expected.collision_grid.level_size = {20000.f, 20000.f, 20000.f};
        }

        if ((mask & 2) != 0) {
            fields += " (:cell-size #(5000 5000 20000))";
            expected.collision_grid.cell_size = sim::OverlapResponseConfig{}.cell_size;
        }

        auto authored{minimal_source()};
        authored.replace(authored.find("game-settings"),
                         13,
                         std::format(R"((copy-with
                (copy-with game-settings (:fighters (:speed 7000))
                  (:collision-grid (:cell-size #(2500 2500 10000))))
                (:collision-grid{})))",
                                     fields));
        auto const definition{read_test_level(authored)};
        EXPECT_PRED_FORMAT2(structurally_equal, expected, definition.settings());
    }
}
TEST(IojLevelAuthoringCollisionGrid, RejectsMalformedAndInvalidExplicitDimensions) {
    for (auto const grid :
         {"(:cell-size #(0 1 1))",
          "(:level-size '(+nan.0 1 1))",
          "(:level-size #(2000 2000 2000)) (:cell-size #(0.00001 0.00001 0.00001))",
          "(:cell-size #(1 1 1)) (:cell-size #(2 2 2))",
          "(:unknown '(1 1 1))"}) {
        auto source{minimal_source()};
        source.replace(source.find("game-settings"),
                       13,
                       std::format("(copy-with game-settings (:collision-grid {}))", grid));
        EXPECT_DEATH(static_cast<void>(read_test_level(source)), "") << grid;
    }
}

TEST(IojLevelAuthoringCatalog, RejectsDuplicatesCyclesAndUnavailableDependencies) {
    s7::S7Sources sources;
    DefinitionStorage<LevelDefinition> levels;
    levels.append(add_source(sources, "a.scm"), checked_level("a", {LevelId{"b"}}));
    levels.append(add_source(sources, "b.scm"), checked_level("b", {LevelId{"a"}}));
    EXPECT_DEATH(static_cast<void>(DefinitionCatalog(std::move(levels), {})), "");
    DefinitionStorage<LevelDefinition> missing;
    missing.append(add_source(sources, "d.scm"), checked_level("d", {LevelId{"missing"}}));
    EXPECT_DEATH(static_cast<void>(DefinitionCatalog(std::move(missing), {})), "");
    DefinitionStorage<LevelDefinition> duplicates;
    duplicates.append(add_source(sources, "first.scm"), checked_level("same"));
    duplicates.append(add_source(sources, "second.scm"), checked_level("same"));
    EXPECT_DEATH(static_cast<void>(DefinitionCatalog(std::move(duplicates), {})), "");
    DefinitionStorage<CampaignDefinition> campaigns;
    campaigns.append(add_source(sources, "first.scm"),
                     make_campaign(CampaignId{"same"}, "First", {LevelId{"a"}}));
    campaigns.append(add_source(sources, "second.scm"),
                     make_campaign(CampaignId{"same"}, "Second", {LevelId{"a"}}));
    DefinitionStorage<LevelDefinition> valid;
    valid.append(add_source(sources, "a.scm"), checked_level("a"));
    EXPECT_DEATH(static_cast<void>(DefinitionCatalog(std::move(valid), std::move(campaigns))), "");
}

TEST(IojLevelAuthoringCatalog, OrdersValidCampaigns) {
    s7::S7Sources sources;
    DefinitionStorage<LevelDefinition> levels;
    levels.append(add_source(sources, "valid.scm"), checked_level("valid"));
    DefinitionStorage<CampaignDefinition> campaigns;
    campaigns.append(add_source(sources, "zulu.scm"),
                     make_campaign(CampaignId{"zulu"}, "Zulu", {LevelId{"valid"}}));
    campaigns.append(add_source(sources, "second-alpha.scm"),
                     make_campaign(CampaignId{"b"}, "alpha", {LevelId{"valid"}}));
    campaigns.append(add_source(sources, "first-alpha.scm"),
                     make_campaign(CampaignId{"a"}, "Alpha", {LevelId{"valid"}}));
    DefinitionCatalog catalog{std::move(levels), std::move(campaigns)};
    ASSERT_EQ(catalog.levels.definitions.size(), 1u);
    EXPECT_EQ(catalog_category(catalog.levels.definitions[0]), LevelCatalogCategory::Playable);
    auto const& entries{catalog.campaigns.entries};
    ASSERT_EQ(catalog.campaigns.definitions.size(), 3u);
    EXPECT_EQ(sources.path(entries[0].source), "first-alpha.scm");
    EXPECT_EQ(sources.path(entries[1].source), "second-alpha.scm");
    EXPECT_EQ(sources.path(entries[2].source), "zulu.scm");
    EXPECT_EQ(catalog.campaigns.definitions[entries[0].index].id.value, "a");

    auto camera{make_level("camera")};
    camera.player_entity_id = {};
    camera.entities[0].archetype = EntityArchetype::CapitalShip;
    camera.camera = LevelCameraDefinition{.offset_direction = {-1., 0., 0.}, .distance = 1000.};
    camera.camera->target_entity_ids.push_back(EntityId{"player"});
    auto const definition{LevelDefinition::make(std::move(camera))};
    EXPECT_EQ(catalog_category(definition), LevelCatalogCategory::BattleViewer);
}

TEST(IojLevelAuthoringFixtures, ReadsEveryCheckedInLevelAndCampaign) {
    s7::S7Sources sources;
    std::string_view const root{IOJ_LEVEL_SCRIPTS};
    FrameArray<char> buffer;
    auto catalog{read_root_file(sources, paths::join(root, "catalog.scm", buffer))};
    auto const benchmark_path{paths::join(root, "Batch_benchmark/Batch_benchmark.scm", buffer)};
    static_cast<void>(load_level(std::nullopt, benchmark_path));
    EXPECT_FALSE(catalog.levels.definitions.empty());
    EXPECT_FALSE(catalog.campaigns.definitions.empty());
}
}
