#include "module_fixture.h"
#include <ioj/constrained_numbers.h>
#include <ioj/file_manager.h>
#include <ioj/files.h>
#include <ioj/input/logical/flight_mapping.h>
#include <ioj/input/physical/physical_key.h>
#include <ioj/levels/authoring/game_configuration.h>
#include <ioj/levels/authoring/level_definition_writer.h>
#include <ioj/levels/authoring/level_inputs.h>
#include <ioj/levels/authoring/level_inputs_reader.h> // IWYU pragma: keep
#include <ioj/levels/authoring/level_parser.h>
#include <ioj/levels/authoring/script_file.h>
#include <ioj/levels/entity_archetype.h>
#include <ioj/levels/entity_spawn_definition.h>
#include <ioj/levels/identifiers.h>
#include <ioj/levels/level_definition.h>
#include <ioj/levels/logic_payloads.h>
#include <ioj/levels/team.h>
#include <ioj/paths.h>
#include <ioj/s7/interpreter.h>
#include <ioj/s7/read_mode.h>
#include <ioj/s7/reader.h>
#include <ioj/s7/sources.h>
#include <ioj/settings/game_window_mode.h>
#include <ioj/settings/launch_display_mode.h>
#include <ioj/settings/player_settings.h>
#include <ioj/settings/screen_resolution.h>
#include <ioj/settings/settings.h>
#include <ioj/settings/window_display_settings.h>
#include <ioj/string_encoding.h>
#include <ioj/strings.h>
#include <ioj/testing/files.h>
#include <ioj/vector.h>
#include <ioj/virtual_array.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

namespace ioj::levels::authoring::tests {
using ioj::testing::write_files;
namespace {
auto module_source(std::string_view name, std::string_view value) -> std::string {
    std::string imports;
    if (name == "game-settings") {
        imports = settings_imports;
    } else if (name == "level-definition") {
        imports = level_imports;
    }
    return std::format("{0}(export {1})\n(define {1} {2})\n", imports, name, value);
}
constexpr EntityId player_id{*try_encode_embedded("ship")};

auto player_entities() -> VirtualArray<EntitySpawnDefinition> {
    VirtualArray<EntitySpawnDefinition> entities;
    entities.push_back(
        {.id = player_id, .archetype = EntityArchetype::PlayerFighter, .team = Team::Blue});
    return entities;
}

auto minimal_source() -> std::string {
    return R"((level :settings game-settings :id 'test :player 'player
      :entities (list (entity :id 'player :archetype 'player-fighter :team 'blue
        :position #(0 0 0) :rotation #(0 0 0)))))";
}
}

static_assert(!std::is_convertible_v<EntityId, Team>);
static_assert(!std::is_convertible_v<std::string, LevelId>);
static_assert(!std::is_default_constructible_v<LevelDefinition>);
static_assert(std::is_same_v<decltype(std::declval<LevelDefinition&>().entities()),
                             std::span<EntitySpawnDefinition const>>);

TEST(IojSettings, LaunchAndRunningDisplayOverridesLeavePreferencesUnchanged) {
    s7::S7Sources sources;
    TemporaryLevelDirectory directory;
    FrameArray<char> path_buffer;
    auto const path{paths::join(directory.path(), "Config/preferences.scm", path_buffer)};
    auto& files{sources.files()};
    auto const preferences{files.register_path(path)};
    ScreenResolution const desktop{2560, 1440};
    auto const defaults{read_user_settings(sources, IOJ_LEVEL_SCRIPTS, preferences, desktop)};
    EXPECT_EQ(defaults.video.resolution, desktop);
    EXPECT_EQ(read_user_settings(sources, IOJ_LEVEL_SCRIPTS, preferences, desktop), defaults);
    ASSERT_TRUE(write_files({{path, R"(
        (import "Libraries/records.scm" copy-with)
        (import "Libraries/constructors.scm" screen-resolution)
        (import "Settings/user-defaults.scm" (preferences base))
        (export preferences)
        (define preferences (copy-with base
          (:video (:window-mode 'borderless) (:resolution (screen-resolution 960 540))
                  (:vsync #t) (:frame-rate-limit 60))
          (:audio (:master-volume 0.75)))))"}}));

    PlayerSettings first;
    PlayerSettings second;
    first.load(sources, IOJ_LEVEL_SCRIPTS, preferences, desktop, LaunchDisplayMode::Windowed);
    second.load(sources, IOJ_LEVEL_SCRIPTS, preferences, desktop, std::nullopt);
    first.set_running_display({GameWindowMode::Windowed, {800, 500}});
    EXPECT_EQ(first.applied().video.window_mode, GameWindowMode::Windowed);
    EXPECT_EQ(first.applied().video.resolution, (ScreenResolution{800, 500}));
    EXPECT_EQ(second.launch_display_mode(), LaunchDisplayMode::Borderless);

    EXPECT_EQ(first.launch_display_mode(), LaunchDisplayMode::Windowed);
    EXPECT_EQ(second.display().resolution, (ScreenResolution{960, 540}));
    EXPECT_TRUE(second.applied().video.vsync);
    EXPECT_EQ(second.applied().video.frame_rate_limit, 60.f);
    EXPECT_EQ(second.applied().audio.master_volume, 0.75f);
    EXPECT_EQ(read_user_settings(sources, IOJ_LEVEL_SCRIPTS, preferences, desktop),
              second.applied());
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
    EXPECT_EQ(loaded.controls.mouse_turn_sensitivity, 2.f);
    ASSERT_TRUE(files.remove_tree(files.register_path(paths::parent(paths::parent(ini)))));
    auto const reloaded{read()};
    EXPECT_EQ(reloaded, loaded);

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
    ASSERT_TRUE(write_files({{path, R"(
      (import "Libraries/records.scm" copy-with)
      (import "Settings/user-defaults.scm" (preferences base))
      (export preferences)
      (define preferences (copy-with base
        (:controls (:mouse-turn-sensitivity 2) (:invert-mouse-pitch #t)
          (:bindings (:Flight.Boost.KeyboardMouse 'B) (:Flight.FirePrimary.Gamepad 'Unbound))))))"}}));
    auto const personal{read()};
    EXPECT_EQ(personal.controls.bindings[FlightMapping::FlightFirePrimaryGamepad],
              PhysicalKey::Unbound);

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
    EXPECT_EQ(updated.audio.music_volume, 0.375f);
    EXPECT_EQ(updated.controls.bindings[FlightMapping::FlightBoostKeyboardMouse], PhysicalKey::B);
    EXPECT_EQ(updated.controls.bindings[FlightMapping::FlightBrakeKeyboardMouse], PhysicalKey::H);
    EXPECT_EQ(updated.controls.mouse_turn_sensitivity, 2.f);
    EXPECT_TRUE(updated.controls.invert_mouse_pitch);
    EXPECT_TRUE(updated.controls.invert_mouse_yaw);
    ASSERT_TRUE(files.remove_file(preferences));
    auto const reset{read()};
    EXPECT_EQ(reset.controls.mouse_turn_sensitivity, 1.f);
    EXPECT_EQ(reset.controls.bindings[FlightMapping::FlightBoostKeyboardMouse], PhysicalKey::G);
    EXPECT_EQ(reset.controls.bindings[FlightMapping::FlightFirePrimaryGamepad],
              initial.controls.bindings[FlightMapping::FlightFirePrimaryGamepad]);
    EXPECT_EQ(read(), reset);
}

TEST(IojSettings, RequiresExplicitImportsAndCompleteSettings) {
    s7::S7Sources sources;
    ModuleFixture missing{"value", "(screen-resolution 800 600)"};
    EXPECT_DEATH(
        static_cast<void>(read_script_file(sources, missing.path(), IOJ_LEVEL_SCRIPTS, "value")),
        "");
    Strings strings;
    EXPECT_DEATH(static_cast<void>(read_test_level(strings, R"((level :id 'missing))")), "");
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
    LevelDefinition const level{LevelId{"owned"}, player_id, {}, {}, player_entities(), {}, {}, {}};

    EXPECT_DEATH(
        static_cast<void>(LevelDefinition{LevelId{"owned"}, player_id, {}, {}, {}, {}, {}, {}}),
        "");
    EXPECT_EQ(level.id(), LevelId{"owned"});
    EXPECT_EQ(level.entities().size(), 1u);
}

TEST(IojLevelAuthoringReader, IntegerFieldsRequireExactInt32Values) {
    Strings strings;
    auto const read{[&](std::string_view const value) {
        return read_test_level(strings,
                               std::format(
                                   R"((level :settings game-settings :id 'integer :player 'player
              :entities (list (entity :id 'player :archetype 'player-fighter :team 'blue
                :position #(0 0 0) :health {}))))",
                                   value));
    }};

    auto const valid{read("2147483647.0")};
    EXPECT_EQ(valid.entities()[0].health->get().value(), std::numeric_limits<std::int32_t>::max());

    EXPECT_DEATH(static_cast<void>(read("2147483648")), "");
}

TEST(IojLevelAuthoringReader, ValidatesSharedSettingsAtLevelInput) {
    auto const ast{read_test_value(R"((level :id 'sky
        :settings (copy-with game-settings (:starfield (:star (:scale 0))))))")};
    Strings strings;
    EXPECT_DEATH(static_cast<void>(read_level_input(ast, ast.root, strings)), "");
}

TEST(IojLevelAuthoringReader, DecodesGraphInputsBeforeResolvingReferences) {
    auto const ast{read_test_value(R"((level :settings game-settings :id 'typed
      :entities (list (entity :archetype 'capital-ship :team 'blue :position #(1 2 3)))
      :logic (logic (on :when (entity-destroyed 'missing) :do (win 'blue)))))")};
    Strings strings;
    auto const input{s7::read<LevelInput>(ast, ast.root, s7::ReadMode::Create, strings)};
    ASSERT_EQ(input.logic.expressions[0].kind(), ExprKind::EntityDestroyed);
    EXPECT_EQ(input.logic.payloads.destroyed[input.logic.expressions[0].index()].entity,
              EntityId{strings.intern("missing")});
    EXPECT_DEATH(static_cast<void>(parse_level(ast, ast.root, strings)), "");
}

TEST(IojLevelAuthoringReader, FloatFieldsRequireRepresentableValues) {
    Strings strings;
    auto const read{[&](std::string_view value) {
        return read_test_level(strings,
                               std::format(R"(
          (level :settings game-settings :id 'floats :player 'player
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
    Strings strings;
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
        EXPECT_DEATH(read_test_level(strings, source), "");
    }
}

TEST(IojLevelAuthoringReader, RejectsCombinationalCyclesAndAuthoredLatchFeedback) {
    Strings strings;
    for (auto logic : {
             "#(:logic (#(:all-of (1)) #(:not-of (0))) () 0 () () ())",
             "#(:logic (#(:latched-true 0)) ((0 0)) 0 () () ())",
             "#(:logic (#(:not-of ())) () 0 () () ())",
         }) {
        SCOPED_TRACE(logic);
        auto source{minimal_source()};
        source.insert(source.size() - 1, std::format(" :logic {}", logic));
        EXPECT_DEATH(read_test_level(strings, source), "");
    }
}

TEST(IojLevelAuthoringReader, ReadsFileWithRootRelativeLibrary) {
    TemporaryLevelDirectory directory;
    auto source{minimal_source()};
    source.replace(source.find("'test"), 5, "benchmark-id");
    FrameArray<char> path_buffer;
    auto const path{paths::join(directory.path(), "Level/Level.scm", path_buffer)};
    FrameArray<char> metadata_buffer;
    auto const metadata{paths::join(directory.path(), "Libraries/metadata.scm", metadata_buffer)};
    auto& files{directory.files()};
    ASSERT_TRUE(files.create_directory(files.register_path(paths::parent(path))));
    ASSERT_TRUE(write_files({
        {metadata, module_source("benchmark-id", "'loaded")},
        {path,
         "(import \"Libraries/metadata.scm\" benchmark-id)\n" +
             module_source("level-definition", source)},
    }));
    Strings strings;
    auto const result{load_level(strings, std::nullopt, path)};
    EXPECT_EQ(result.id(), LevelId{"loaded"});

    FrameArray<char> nested_buffer;
    auto const nested{paths::join(directory.path(), "Libraries/level.scm", nested_buffer)};
    ASSERT_TRUE(CopyFileA(path.data(), nested.data(), TRUE));
    auto const draft{module_source("benchmark-id", "'draft")};
    s7::ModuleInput module{metadata, draft};
    auto preview{load_level(strings, directory.path(), nested, &module)};
    EXPECT_TRUE(module.imported);
    EXPECT_EQ(preview.id(), LevelId{"draft"});
    auto saved{load_level(strings, directory.path(), nested)};
    EXPECT_EQ(saved.id(), LevelId{"loaded"});

    module.path = path;
    auto standalone{load_level(strings, directory.path(), nested, &module)};
    EXPECT_FALSE(module.imported);
    EXPECT_EQ(standalone.id(), LevelId{"loaded"});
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
TEST(IojLevelAuthoringReader, ParsesClosedVocabulariesWithoutTeamDeclarations) {
    auto source{minimal_source()};
    Strings strings;
    auto const result{read_test_level(strings, source)};
    EXPECT_EQ(participating_team_count(result), 1u);
    ASSERT_EQ(result.entities().size(), 1u);
    EXPECT_EQ(result.entities().front().team, Team::Blue);
    EXPECT_EQ(result.entities().front().archetype, EntityArchetype::PlayerFighter);
}
TEST(IojLevelAuthoringReader, PreservesAnonymousEntitiesAndDefaultsRotations) {
    auto const source{
        R"((level :settings game-settings :id 'defaults :player 'player
      :entities (list
        (entity :id 'player :archetype 'player-fighter :team 'blue :position #(0 0 0))
        (entity :archetype 'capital-ship :team 'red :position #(1 2 3))
        (entity :id 'Red-Flagship :archetype 'capital-ship :team 'red :position #(4 5 6))
        (entity :archetype 'static-turret :team 'red :position #(7 8 9))
        (entity :archetype 'capital-ship :team 'red :position #(10 11 12) :spawn-time-seconds 3)
        (entity :archetype 'static-turret :team 'blue :position #(13 14 15)))))"};
    Strings strings;
    auto const result{read_test_level(strings, source)};
    std::array<EntityId, 6> expected{};
    expected[0] = EntityId{strings.intern("player")};
    expected[2] = EntityId{strings.intern("red-flagship")};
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
    Strings strings;
    for (auto const properties : {":id #f",
                                  ":id 17",
                                  ":id (string->symbol \"\")",
                                  ":id 'player",
                                  ":rotation #f",
                                  ":rotation #(0 0)",
                                  ":rotation #(0 bad 0)",
                                  ":rotation #(0 +inf.0 0)"}) {
        auto const source{std::format(
            R"((level :settings game-settings :id 'invalid :player 'player
          :entities (list
            (entity :id 'player :archetype 'player-fighter :team 'blue :position #(0 0 0))
            (entity :archetype 'static-turret :team 'red :position #(1 2 3) {}))))",
            properties)};
        EXPECT_DEATH(static_cast<void>(read_test_level(strings, source)), "") << properties;
    }
}
TEST(IojLevelAuthoringReader, SharesAuthoredNamesAcrossLevelsAndLeavesAnonymousIdsEmpty) {
    Strings strings;
    for (auto const name : {"first", "second"}) {
        auto const definition{read_test_level(strings,
                                              std::format(R"(
          (level :settings game-settings :id '{} :player 'player
            :entities (list
              (entity :id 'player :archetype 'player-fighter :team 'blue :position #(0 0 0))
              (entity :archetype 'static-turret :team 'red :position #(1 2 3)))))",
                                                          name))};
        ASSERT_EQ(definition.entities().size(), 2u);
        EXPECT_EQ(definition.entities().front().id, EntityId{strings.intern("player")});
        EXPECT_TRUE(definition.entities().back().id.empty());
    }
}
TEST(IojLevelAuthoringReader, MapsPositionsAndConstructsExplicitIdsInScheme) {
    Strings strings;
    auto const result{read_test_level(strings, R"((level :settings game-settings :id 'formation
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
    EXPECT_EQ(result.entities()[0].id, EntityId{strings.intern("flagship-0")});
    EXPECT_EQ(result.entities()[1].id, EntityId{strings.intern("flagship-1")});
    EXPECT_DOUBLE_EQ(result.entities()[1].position.x(), 100.0);
    EXPECT_TRUE(result.entities()[2].id.empty());
    EXPECT_TRUE(result.entities()[3].id.empty());
    EXPECT_DOUBLE_EQ(result.entities()[3].position.y(), 10.0);
    EXPECT_DOUBLE_EQ(result.entities()[3].position.z(), 20.0);
}
TEST(IojLevelAuthoringReader, DerivesDistinctTeamsIncludingScheduledSpawns) {
    auto entities{player_entities()};
    entities.emplace_back(
        EntitySpawnDefinition{.archetype = EntityArchetype::CapitalShip,
                              .team = Team::Red,
                              .spawn_time_seconds = NonNegativeFinite<double>{10.0}});
    entities.emplace_back(
        EntitySpawnDefinition{.archetype = EntityArchetype::CapitalShip, .team = Team::Blue});
    LevelDefinition const valid{
        LevelId{"teams"}, player_id, {}, {}, std::move(entities), {}, {}, {}};
    EXPECT_EQ(participating_team_count(valid), 2u);
    entities = player_entities();
    entities.push_back({.archetype = EntityArchetype::CapitalShip, .team = static_cast<Team>(255)});
    EXPECT_DEATH(static_cast<void>(LevelDefinition{
                     LevelId{"teams"}, player_id, {}, {}, std::move(entities), {}, {}, {}}),
                 "");
}
TEST(IojLevelAuthoringReader, RejectsUnknownTeamAndArchetypeIndependently) {
    Strings strings;
    auto source{minimal_source()};
    source.replace(source.find("'player-fighter"), 15, "'unknown-ship");
    EXPECT_DEATH(read_test_level(strings, source), "");
    source = minimal_source();
    source.replace(source.find(":team 'blue"), 11, ":team 'unknown-team");
    EXPECT_DEATH(read_test_level(strings, source), "");
}
TEST(IojLevelAuthoringReader, RejectsMissingPropertiesOddListsAndWrongTags) {
    Strings strings;
    for (auto const source : {"(level)", "(level :id)", "'(level :id x)", "(level 'id 'x)"}) {
        EXPECT_DEATH(static_cast<void>(read_test_level(strings, source)), "") << source;
    }
}
TEST(IojLevelAuthoringCollisionGrid, RejectsMalformedAndInvalidExplicitDimensions) {
    Strings strings;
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
        EXPECT_DEATH(static_cast<void>(read_test_level(strings, source)), "") << grid;
    }
}

TEST(IojLevelAuthoringFixtures, ReadsCheckedInLevelsDirectly) {
    Strings strings;
    for (auto const path : {IOJ_LEVEL_SCRIPTS "/Batch_benchmark/Batch_benchmark.scm",
                            IOJ_LEVEL_SCRIPTS "/big_battle/big_battle.scm",
                            IOJ_LEVEL_SCRIPTS "/defend_capital/defend_capital.scm",
                            IOJ_LEVEL_SCRIPTS "/DevThreeSecondFailure/DevThreeSecondFailure.scm"}) {
        SCOPED_TRACE(path);
        auto const level{load_level(strings, std::nullopt, path)};
        EXPECT_FALSE(level.id().empty());
    }
}
}
