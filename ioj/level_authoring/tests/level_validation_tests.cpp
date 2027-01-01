#include <ioj/levels/level_definition.h>
#include <ioj/string_encoding.h>
#include <ioj/virtual_array.h>

#include <gtest/gtest.h>

#include <limits>
#include <optional>
#include <utility>

namespace ioj::levels::validation_tests {
namespace {
constexpr EntityId blue{*try_encode_embedded("blue")};
constexpr EntityId red{*try_encode_embedded("red")};
constexpr EntityId missing{*try_encode_embedded("other")};

auto camera_settings() -> LevelCameraDefinition {
    LevelCameraDefinition camera{.offset_direction = {-1., -1., .5}, .distance = 10000.};
    camera.target_entity_ids.push_back(blue);
    camera.target_entity_ids.push_back(red);
    return camera;
}

auto level_entities() -> VirtualArray<EntitySpawnDefinition> {
    VirtualArray<EntitySpawnDefinition> entities;
    entities.push_back({.id = blue, .archetype = EntityArchetype::CapitalShip, .team = Team::Blue});
    entities.push_back({.id = red, .archetype = EntityArchetype::CapitalShip, .team = Team::Red});
    return entities;
}

auto camera_level(std::optional<LevelCameraDefinition> camera,
                  VirtualArray<EntitySpawnDefinition> entities = level_entities(),
                  LevelId id = LevelId{"camera"},
                  LogicDefinition logic = {},
                  EntityId player = {}) -> LevelDefinition {
    return LevelDefinition{std::move(id),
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
    return LevelDefinition{LevelId{"grid"},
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
    EXPECT_DEATH(static_cast<void>(camera_level(camera_settings(), level_entities(), LevelId{})),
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
    logic.expressions.push_back(logic.payloads.add(EntityDestroyedExpr{missing}));
    EXPECT_DEATH(static_cast<void>(camera_level(
                     camera_settings(), level_entities(), LevelId{"camera"}, std::move(logic))),
                 "");
}

TEST(LevelDefinition, CameraAndPlayerAreMutuallyExclusive) {
    auto entities{level_entities()};
    entities[0].archetype = EntityArchetype::PlayerFighter;
    EXPECT_DEATH(static_cast<void>(camera_level(
                     camera_settings(), std::move(entities), LevelId{"camera"}, {}, blue)),
                 "");
    EXPECT_DEATH(static_cast<void>(camera_level(std::nullopt)), "");
}

TEST(LevelDefinition, CameraTargetsMustBeUniqueDeclaredEntities) {
    auto camera{camera_settings()};
    camera.target_entity_ids[1] = blue;
    EXPECT_DEATH(static_cast<void>(camera_level(std::move(camera))), "");
    camera = camera_settings();
    camera.target_entity_ids[0] = missing;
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
