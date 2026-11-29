#pragma once
#include <ioj/levels/authoring/level_inputs.h>
#include <ioj/levels/level_definition.h>

#include <string>
#include <vector>

namespace ioj::s7 {
struct Ast;
}

namespace ioj::settings {
struct EntityGeometry;
}

namespace ioj::levels::authoring {
[[nodiscard]] auto make_entity_input(EntitySpawnDefinition const& entity) -> EntityInput;
[[nodiscard]] auto serialize_entity_geometry(settings::EntityGeometry const& geometry)
    -> std::string;
[[nodiscard]] auto equivalent_entities(std::vector<EntityInput> const& left,
                                       std::vector<EntityInput> const& right) -> bool;
// Keep the explicit settings fields from the decoded editor scene across exports.
[[nodiscard]] auto emit_editor_level_source(LevelInput const& level,
                                            s7::Ast const* saved_scene = nullptr) -> std::string;
}
