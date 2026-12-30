#include "module_fixture.h"
#include <ioj/levels/authoring/definition_reader.h>
#include <ioj/levels/authoring/level_definition_writer.h>
#include <ioj/levels/authoring/level_parser.h>
#include <ioj/s7/reader.h>
#include <ioj/testing/files.h>

#include <gtest/gtest.h>

#include <chrono>
#include <format>

namespace ioj::levels::authoring::tests {
namespace {
template <typename T>
auto decode_record(std::string_view source) -> T {
    auto const ast{read_test_value(source).transform_error(format_diagnostics).value()};
    return s7::read<T>(ast, ast.root, "record").value();
}
}

TEST(SchemeRecords, EditorKeepsMandatoryEntityDefaultsAndOnlyTheChangedOption) {
    LevelInput input{};
    input.id = LevelId{"example"};
    input.entities.push_back({.spawn_time_seconds{4.0}});

    auto const source{emit_editor_level_source(input)};
    EXPECT_TRUE(source.contains(":archetype 'player-fighter"));
    EXPECT_TRUE(source.contains(":team 'white"));
    EXPECT_TRUE(source.contains(":position (float-vector"));
    EXPECT_TRUE(source.contains(":spawn-time-seconds 4.0"));
    for (auto key :
         {":rotation", ":health", ":laser-damage", ":initial-spawn-delay", ":spawn-cooldown"}) {
        EXPECT_FALSE(source.contains(key)) << key;
    }
}

TEST(SchemeRecords, NestedDataHasIndependentValueSemantics) {
    EXPECT_TRUE(decode_record<bool>(R"(
      (let* ((original game-settings) (second (deep-copy game-settings))
             (argument (list (vector (string-copy "hello"))))
             (level-data (catalog :levels argument))
             (cloned (deep-copy level-data)))
        (record-set! second :fighters :laser :damage 22)
        (string-set! (vector-ref (car argument) 0) 0 #\x)
        (and (equal? level-data cloned)
             (not (= (record-ref second :fighters :laser :damage)
                     (record-ref original :fighters :laser :damage)))
             (begin (string-set! (vector-ref (car (record-ref cloned :levels)) 0) 1 #\x)
                    (equal? (vector-ref (car (record-ref level-data :levels)) 0) "hello")))))"));
}

TEST(SchemeRecords, DefaultsAreIndependentAndOptionalKeywordsRemainOverridable) {
    EXPECT_TRUE(decode_record<bool>(R"(
      (let* ((make (lambda () (entity :team 'blue :archetype 'fighter :position #(1 2 3))))
             (first (make)) (second (make))
             (changed (copy-with second (:spawn-time-seconds 4) (:health :none))))
        (vector-set! (record-ref first :rotation) 0 90)
        (and (equal? (record-ref second :rotation) #(0 0 0))
             (= (record-ref second :spawn-time-seconds) 0)
             (= (record-ref changed :spawn-time-seconds) 4)
             (eq? (record-ref changed :health) :none))))"));
    EXPECT_FALSE(read_test_value("(entity :team 'blue :position #(1 2 3))"));
}

TEST(SchemeRecords, RecursiveOverridesEvaluateOnceInOrder) {
    EXPECT_TRUE(decode_record<bool>(R"(
      (let* ((count 0) (next (lambda () (set! count (+ count 1)) count))
             (laser-value (copy-with (record-ref game-settings :fighters :laser) (:damage 42)))
             (source game-settings)
             (result (copy-with (begin (next) source)
                       (:tick)
                       (:fighters (:speed (next)) (:laser laser-value))
                       (:turrets (:laser (:damage (next)))))))
        (record-set! laser-value :damage 0)
        (and (= count 3) (= (record-ref result :fighters :speed) 2)
             (= (record-ref result :fighters :laser :damage) 42)
             (= (record-ref result :turrets :laser :damage) 3)
             (equal? (record-ref source :tick) (record-ref result :tick))
             (equal? (deep-copy source) (copy-with source))
             (equal? (record-ref (copy-with (catalog) (:levels '(:foo 100))) :levels)
                     '(:foo 100)))))"));
}

TEST(SchemeRecords, RejectInvalidPathsAndSyntax) {
    for (auto source : {"(level :title \"Missing id\")",
                        "(catalog :levels #f :levels ())",
                        "(catalog :levels :none :levels ())",
                        "(copy-with game-settings (:bad))",
                        "(copy-with game-settings (:tick (:missing)))",
                        "(copy-with game-settings (:tick) (:tick))",
                        "(copy-with game-settings (:tick (:time-scale 1) 3))",
                        "(copy-with game-settings (:tick 1 2))",
                        "(copy-with game-settings :tick 2)",
                        "(record-ref (record-ref game-settings :fighters :laser) :damage :missing)",
                        "(record-set! (record-ref game-settings :fighters :laser) :other 1)",
                        "(let ((v (vector 0))) (vector-set! v 0 v) (deep-copy v))",
                        "(deep-copy (lambda () 1))"}) {
        EXPECT_FALSE(read_test_value(source)) << source;
    }
}

TEST(SchemeRecords, PreserveContainerShapeAndPositionalFields) {
    EXPECT_TRUE(decode_record<bool>(R"(
      (let* ((r (screen-resolution 800 600)) (changed (copy-with r (:width 1024)))
             (pair (deep-copy (cons 'a 1/3)))
             (original (vector (int-vector 42) (byte-vector 1) (float-vector 1.25)))
             (items (deep-copy original))
             (matrix (make-vector (list 2 3) (string-copy "abc")))
             (duplicate (deep-copy matrix)))
        (string-set! (vector-ref duplicate 1 2) 1 #\x)
        (int-vector-set! (vector-ref items 0) 0 7)
        (and (= (record-ref r :width) 800) (= (record-ref changed :width) 1024)
             (eq? :none (record-ref (entity :team 'blue :archetype 'fighter :position #(0 0 0)) :health))
             (equal? pair '(a . 1/3)) (equal? (vector-dimensions duplicate) '(2 3))
             (equal? (vector-ref matrix 1 2) "abc")
             (int-vector? (vector-ref items 0)) (byte-vector? (vector-ref items 1))
             (float-vector? (vector-ref items 2))
             (= (int-vector-ref (vector-ref original 0) 0) 42))))"));
}

TEST(SchemeRecords, ConstructorsAndSettersCopyEntityCollectionsIntoSchemaSlots) {
    EXPECT_TRUE(decode_record<bool>(R"(
      (let* ((position (vector 1 2 3))
             (entity-value (entity :position position :team 'blue :archetype 'fighter))
             (items (list entity-value))
             (first (level :settings game-settings :entities items :title "Example" :id 'example))
             (second (level :settings game-settings :id 'second :title "Second")))
        (record-set! second :entities (record-ref first :entities))
        (vector-set! position 0 42)
        (record-set! entity-value :team 'red)
        (record-set! (car (record-ref second :entities)) :position #(9 8 7))
        (and (eq? 'blue (record-ref (car (record-ref first :entities)) :team))
             (equal? #(1 2 3) (record-ref (car (record-ref first :entities)) :position))
             (equal? () (record-ref (car (record-ref (logic (all-of)) :expressions)) :children)))))"));
}

TEST(SchemeRecords, MinePlacementsPreserveFieldDefinitions) {
    LevelInput input{};
    input.id = LevelId{"field"};
    input.title = "Field";
    input.mines.push_back({{123, 456, 789}});
    input.minefields.push_back({{1000, 2000, 3000}, MinefieldShape::Box, {100, 200, 300}, 0, 7});
    input.minefields.push_back({{4000, 5000, 6000}, MinefieldShape::Sphere, {}, 1000, 12});
    auto const source{emit_editor_level_source(input)};
    auto const directory{std::filesystem::temp_directory_path() /
                         std::format("ioj-minefield-{}",
                                     std::chrono::steady_clock::now().time_since_epoch().count())};
    std::filesystem::create_directories(directory);
    auto const scene{directory / "editor-config.scm"};
    ASSERT_TRUE(testing::write_files({{scene, source}}));
    s7::S7Sources sources;
    auto const ast{DefinitionReader{IOJ_LEVEL_SCRIPTS}.read_script_file(sources, scene, "scene")};
    ASSERT_TRUE(ast) << format_diagnostics(ast.error());
    auto const decoded{read_level_input(*ast, ast->root)};
    ASSERT_TRUE(decoded);
    EXPECT_EQ(decoded->mines, input.mines);
    EXPECT_EQ(decoded->minefields, input.minefields);
    std::filesystem::remove_all(directory);
}

TEST(SchemeRecords, GeneratedSkeletonFollowsDefaultsAndKeepsSceneIndependent) {
    auto const directory{
        std::filesystem::temp_directory_path() /
        std::format("ioj-level-{}", std::chrono::steady_clock::now().time_since_epoch().count())};
    std::filesystem::create_directories(directory / "Example");
    copy_script_modules(directory);
    auto const entry{directory / "Example/Example.scm"};
    auto const scene{directory / "Example/editor-config.scm"};
    auto const source{emit_editable_level_source("Example/editor-config.scm")};
    EXPECT_EQ(source,
              "(import \"Example/editor-config.scm\" (scene level-definition))\n(export "
              "level-definition)\n");
    LevelInput input{};
    input.id = LevelId{"example"};
    input.title = "Example";
    input.player = EntityId{"ship"};
    input.entities.push_back(
        {.id = input.player, .archetype = EntityArchetype::PlayerFighter, .team = Team::Blue});
    ASSERT_TRUE(testing::write_files({{entry, source}, {scene, emit_editor_level_source(input)}}));
    DefinitionReader reader{directory};
    auto const first{load_level(reader, entry)};
    ASSERT_TRUE(first) << format_diagnostics(first.error());
    EXPECT_EQ(first->settings().fighters.speed, 4500);

    auto const defaults{directory / "Settings/level-defaults.scm"};
    std::filesystem::rename(defaults, directory / "Settings/original.scm");
    ASSERT_TRUE(testing::write_files({{entry, R"(
      (import "Example/editor-config.scm" scene)
      (import "Libraries/records.scm" copy-with)
      (export level-definition)
      (define level-definition (copy-with scene (:settings (:fighters (:speed 7300))))))"},
                                      {defaults, R"(
      (import "Settings/original.scm" (game-settings base))
      (import "Libraries/records.scm" copy-with)
      (export game-settings)
      (define game-settings (copy-with base (:fighters (:health 99)))))"}}));
    auto const next{load_level(reader, entry)};
    ASSERT_TRUE(next) << format_diagnostics(next.error());
    EXPECT_EQ(next->settings().fighters.speed, 7300);
    EXPECT_EQ(next->settings().fighters.health.ref().value(), 99);

    auto const original{load_level(reader,
                                   ModuleFixture{"level-definition", "original-scene", R"(
      (import "Example/Example.scm" (level-definition edited-level))
      (import "Example/editor-config.scm" (scene original-scene)))"}
                                       .path())};
    ASSERT_TRUE(original) << format_diagnostics(original.error());
    EXPECT_EQ(original->settings().fighters.speed, 4500);
    std::filesystem::remove_all(directory);
}
}
