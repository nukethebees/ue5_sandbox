#pragma once
#include <ioj/levels/authoring/level_inputs.h>

#include <string>

namespace ioj::s7 {
struct Ast;
}

namespace ioj::settings {
struct EntityGeometry;
}

namespace ioj::levels::authoring {
[[nodiscard]] auto serialize_entity_geometry(settings::EntityGeometry const& geometry)
    -> std::string;
// Keep the explicit settings fields from the decoded editor scene across exports.
[[nodiscard]] auto emit_editor_level_source(LevelInput const& level,
                                            s7::Ast const* saved_scene = nullptr) -> std::string;
}
