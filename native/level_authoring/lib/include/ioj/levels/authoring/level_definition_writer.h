#pragma once
#include <ioj/levels/authoring/level_inputs.h>

#include <string>
#include <string_view>

namespace ioj::settings {
struct EntityGeometry;
}

namespace ioj::levels::authoring {
[[nodiscard]] auto serialize_entity_geometry(settings::EntityGeometry const& geometry)
    -> std::string;
[[nodiscard]] auto emit_editable_level_source(std::string_view scene_path) -> std::string;
[[nodiscard]] auto emit_editor_level_source(LevelInput const& level) -> std::string;
}
