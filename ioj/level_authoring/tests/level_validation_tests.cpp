#include <ioj/levels/level_definition.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <limits>
#include <utility>

namespace ioj::levels::validation_tests {
namespace {
auto camera_level() -> LevelDefinitionComponents {
    LevelDefinitionComponents definition{
        .metadata = {.id = LevelId{"camera"}, .title = "Camera"},
        .camera = LevelCameraDefinition{.target_entity_ids = {EntityId{"blue"}, EntityId{"red"}},
                                        .offset_direction = {-1., -1., .5},
                                        .distance = 10000.}};
    definition.entities.push_back(
        {.id = EntityId{"blue"}, .archetype = EntityArchetype::CapitalShip, .team = Team::Blue});
    definition.entities.push_back(
        {.id = EntityId{"red"}, .archetype = EntityArchetype::CapitalShip, .team = Team::Red});
    return definition;
}

void expect_error(LevelDefinitionComponents definition, DiagnosticCode const code) {
    auto const result{LevelDefinition::make(std::move(definition))};
    ASSERT_FALSE(result);
    EXPECT_TRUE(std::ranges::contains(result.error().errors, code, &Diagnostic::code))
        << format_diagnostics(result.error());
}
}

TEST(LevelDefinition, ParTimeRequiresAPositivePlayerLevelTarget) {
    auto const player_level = [](float seconds) {
        auto definition{camera_level()};
        definition.camera.reset();
        definition.entities[0].archetype = EntityArchetype::PlayerFighter;
        definition.player_entity_id = EntityId{"blue"};
        definition.metadata.par_time_seconds = seconds;
        return definition;
    };
    ASSERT_TRUE(LevelDefinition::make(player_level(45.f)));
    for (float const seconds : {0.f, -1.f, std::numeric_limits<float>::infinity()}) {
        SCOPED_TRACE(seconds);
        expect_error(player_level(seconds), DiagnosticCode::InvalidParTime);
    }
    auto definition{camera_level()};
    definition.metadata.par_time_seconds = 45.f;
    expect_error(std::move(definition), DiagnosticCode::UnexpectedParTime);
}

TEST(LevelDefinition, ValidatesResolvedCollisionGridSettings) {
    ASSERT_TRUE(LevelDefinition::make(camera_level()));

    for (auto const value : {0.f, -1.f, std::numeric_limits<float>::infinity()}) {
        SCOPED_TRACE(value);
        auto definition{camera_level()};
        definition.settings.collision_grid.level_size.x() = value;
        expect_error(std::move(definition), DiagnosticCode::InvalidLevelSize);
        definition = camera_level();
        definition.settings.collision_grid.cell_size.x() = value;
        expect_error(std::move(definition), DiagnosticCode::InvalidGridCellSize);
    }

    auto definition{camera_level()};
    definition.settings.collision_grid.level_size = {100000.f, 100000.f, 100000.f};
    definition.settings.collision_grid.cell_size = {1.f, 1.f, 1.f};
    expect_error(std::move(definition), DiagnosticCode::InvalidGridDimensions);

    definition = camera_level();
    definition.settings.collision_grid.level_size = {3.e38f, 1.f, 1.f};
    definition.settings.collision_grid.cell_size = {2.e38f, 1.f, 1.f};
    expect_error(std::move(definition), DiagnosticCode::InvalidGridDimensions);
}

TEST(LevelDefinition, DuplicateAuthoredEntityIdFailsValidation) {
    auto definition{camera_level()};
    definition.entities[1].id = definition.entities[0].id;
    expect_error(std::move(definition), DiagnosticCode::DuplicateEntityId);
}

TEST(LevelDefinition, RejectsMissingIdentityInvalidArchetypesAndNonfinitePlacement) {
    auto definition{camera_level()};
    definition.metadata.id = {};
    expect_error(std::move(definition), DiagnosticCode::MissingLevelId);

    definition = camera_level();
    definition.entities[0].archetype = static_cast<EntityArchetype>(255);
    expect_error(std::move(definition), DiagnosticCode::UnsupportedArchetype);

    definition = camera_level();
    definition.entities[0].position.x() = std::numeric_limits<double>::quiet_NaN();
    expect_error(std::move(definition), DiagnosticCode::InvalidPlacement);
}

TEST(LevelDefinition, LogicEntityReferencesAreValidated) {
    auto definition{camera_level()};
    definition.logic.expressions.push_back(definition.logic.payloads.add(AllExpr{}));
    definition.logic.expressions.push_back(
        definition.logic.payloads.add(EntityDestroyedExpr{EntityId{"missing"}}));
    auto const result{LevelDefinition::make(std::move(definition))};
    ASSERT_FALSE(result);
    auto const& diagnostics{result.error()};
    ASSERT_EQ(diagnostics.errors.size(), 1);
    EXPECT_EQ(diagnostics.errors[0].code, DiagnosticCode::InvalidLogicStructure);
    EXPECT_EQ(diagnostics.strings.view(diagnostics.errors[0].node_path),
              "level.logic.expressions[1].entity");
}

TEST(LevelDefinition, CameraAndPlayerAreMutuallyExclusive) {
    auto definition{camera_level()};
    definition.entities[0].archetype = EntityArchetype::PlayerFighter;
    definition.player_entity_id = EntityId{"blue"};
    expect_error(std::move(definition), DiagnosticCode::ConflictingViewpoints);
    definition = camera_level();
    definition.camera.reset();
    expect_error(std::move(definition), DiagnosticCode::MissingViewpoint);
}

TEST(LevelDefinition, CameraTargetsMustBeUniqueDeclaredEntities) {
    auto definition{camera_level()};
    definition.camera->target_entity_ids = {EntityId{"blue"}, EntityId{"blue"}};
    expect_error(std::move(definition), DiagnosticCode::DuplicateCameraTarget);
    definition = camera_level();
    definition.camera->target_entity_ids = {EntityId{"missing"}};
    expect_error(std::move(definition), DiagnosticCode::CameraTargetNotFound);
    definition = camera_level();
    definition.camera->target_entity_ids.clear();
    expect_error(std::move(definition), DiagnosticCode::MissingCameraTarget);
}

TEST(LevelDefinition, CameraPlacementMustBeFiniteAndNonZero) {
    for (double const distance : {0., std::numeric_limits<double>::infinity()}) {
        auto definition{camera_level()};
        definition.camera->distance = distance;
        expect_error(std::move(definition), DiagnosticCode::InvalidCameraDistance);
    }
    for (auto const direction :
         {Vector3f{}, Vector3f{std::numeric_limits<double>::quiet_NaN(), 0., 0.}}) {
        auto definition{camera_level()};
        definition.camera->offset_direction = direction;
        expect_error(std::move(definition), DiagnosticCode::InvalidCameraOffsetDirection);
    }
}
}
