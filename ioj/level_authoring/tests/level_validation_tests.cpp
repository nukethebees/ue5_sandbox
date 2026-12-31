#include <ioj/levels/level_definition.h>
#include <ioj/virtual_array.h>

#include <gtest/gtest.h>

#include <limits>
#include <optional>
#include <utility>

namespace ioj::levels::validation_tests {
namespace {
auto camera_settings() -> LevelCameraDefinition {
    LevelCameraDefinition camera{.offset_direction = {-1., -1., .5}, .distance = 10000.};
    camera.target_entity_ids.push_back(EntityId{"blue"});
    camera.target_entity_ids.push_back(EntityId{"red"});
    return camera;
}

auto level_entities() -> VirtualArray<EntitySpawnDefinition> {
    VirtualArray<EntitySpawnDefinition> entities;
    entities.push_back(
        {.id = EntityId{"blue"}, .archetype = EntityArchetype::CapitalShip, .team = Team::Blue});
    entities.push_back(
        {.id = EntityId{"red"}, .archetype = EntityArchetype::CapitalShip, .team = Team::Red});
    return entities;
}

auto camera_metadata() -> LevelMetadata {
    return {.id = LevelId{"camera"}, .title = "Camera"};
}

auto camera_level(std::optional<LevelCameraDefinition> camera,
                  VirtualArray<EntitySpawnDefinition> entities = level_entities(),
                  LevelMetadata metadata = camera_metadata(),
                  LogicDefinition logic = {},
                  EntityId player = {}) -> LevelDefinition {
    return LevelDefinition{std::move(metadata),
                           {},
                           std::move(player),
                           std::move(camera),
                           std::move(logic),
                           std::move(entities),
                           {},
                           {},
                           {}};
}

auto grid_level(settings::Settings settings) -> LevelDefinition {
    return LevelDefinition{{.id = LevelId{"grid"}, .title = "Grid"},
                           {},
                           {},
                           camera_settings(),
                           {},
                           level_entities(),
                           {},
                           {},
                           std::move(settings)};
}
}

TEST(LevelDefinition, ParTimeRequiresAPositivePlayerLevelTarget) {
    auto const player_level = [](float seconds) {
        auto entities{level_entities()};
        entities[0].archetype = EntityArchetype::PlayerFighter;
        return LevelDefinition{
            {.id = LevelId{"player"}, .title = "Player", .par_time_seconds = seconds},
            {},
            EntityId{"blue"},
            {},
            {},
            std::move(entities),
            {},
            {},
            {}};
    };
    static_cast<void>(player_level(45.f));
    for (float const seconds : {0.f, -1.f, std::numeric_limits<float>::infinity()}) {
        SCOPED_TRACE(seconds);
        EXPECT_DEATH(static_cast<void>(player_level(seconds)), "");
    }
    EXPECT_DEATH(static_cast<void>(camera_level(
                     camera_settings(),
                     level_entities(),
                     {.id = LevelId{"camera"}, .title = "Camera", .par_time_seconds = 45.f})),
                 "");
}

TEST(LevelDefinition, ValidatesResolvedCollisionGridSettings) {
    static_cast<void>(grid_level({}));

    for (auto const value : {0.f, -1.f, std::numeric_limits<float>::infinity()}) {
        SCOPED_TRACE(value);
        settings::Settings settings{};
        settings.collision_grid.level_size.x() = value;
        EXPECT_DEATH(static_cast<void>(grid_level(std::move(settings))), "");
        settings = {};
        settings.collision_grid.cell_size.x() = value;
        EXPECT_DEATH(static_cast<void>(grid_level(std::move(settings))), "");
    }

    settings::Settings settings{};
    settings.collision_grid.level_size = {100000.f, 100000.f, 100000.f};
    settings.collision_grid.cell_size = {1.f, 1.f, 1.f};
    EXPECT_DEATH(static_cast<void>(grid_level(std::move(settings))), "");

    settings = {};
    settings.collision_grid.level_size = {3.e38f, 1.f, 1.f};
    settings.collision_grid.cell_size = {2.e38f, 1.f, 1.f};
    EXPECT_DEATH(static_cast<void>(grid_level(std::move(settings))), "");
}

TEST(LevelDefinition, DuplicateAuthoredEntityIdFailsValidation) {
    auto entities{level_entities()};
    entities[1].id = entities[0].id;
    EXPECT_DEATH(static_cast<void>(camera_level(camera_settings(), std::move(entities))), "");
}

TEST(LevelDefinition, RejectsMissingIdentityInvalidArchetypesAndNonfinitePlacement) {
    EXPECT_DEATH(
        static_cast<void>(camera_level(camera_settings(), level_entities(), {.title = "Camera"})),
        "");

    auto entities{level_entities()};
    entities[0].archetype = static_cast<EntityArchetype>(255);
    EXPECT_DEATH(static_cast<void>(camera_level(camera_settings(), std::move(entities))), "");

    entities = level_entities();
    entities[0].position.x() = std::numeric_limits<double>::quiet_NaN();
    EXPECT_DEATH(static_cast<void>(camera_level(camera_settings(), std::move(entities))), "");
}

TEST(LevelDefinition, LogicEntityReferencesAreValidated) {
    LogicDefinition logic{};
    logic.expressions.push_back(logic.payloads.add(AllExpr{}));
    logic.expressions.push_back(logic.payloads.add(EntityDestroyedExpr{EntityId{"missing"}}));
    EXPECT_DEATH(static_cast<void>(camera_level(
                     camera_settings(), level_entities(), camera_metadata(), std::move(logic))),
                 "");
}

TEST(LevelDefinition, CameraAndPlayerAreMutuallyExclusive) {
    auto entities{level_entities()};
    entities[0].archetype = EntityArchetype::PlayerFighter;
    EXPECT_DEATH(
        static_cast<void>(camera_level(
            camera_settings(), std::move(entities), camera_metadata(), {}, EntityId{"blue"})),
        "");
    EXPECT_DEATH(static_cast<void>(camera_level(std::nullopt)), "");
}

TEST(LevelDefinition, CameraTargetsMustBeUniqueDeclaredEntities) {
    auto camera{camera_settings()};
    camera.target_entity_ids[1] = EntityId{"blue"};
    EXPECT_DEATH(static_cast<void>(camera_level(std::move(camera))), "");
    camera = camera_settings();
    camera.target_entity_ids[0] = EntityId{"missing"};
    EXPECT_DEATH(static_cast<void>(camera_level(std::move(camera))), "");
    camera = camera_settings();
    camera.target_entity_ids.clear();
    EXPECT_DEATH(static_cast<void>(camera_level(std::move(camera))), "");
}

TEST(LevelDefinition, CameraPlacementMustBeFiniteAndNonZero) {
    for (double const distance : {0., std::numeric_limits<double>::infinity()}) {
        auto camera{camera_settings()};
        camera.distance = distance;
        EXPECT_DEATH(static_cast<void>(camera_level(std::move(camera))), "");
    }
    for (auto const direction :
         {Vector3f{}, Vector3f{std::numeric_limits<double>::quiet_NaN(), 0., 0.}}) {
        auto camera{camera_settings()};
        camera.offset_direction = direction;
        EXPECT_DEATH(static_cast<void>(camera_level(std::move(camera))), "");
    }
}
}
