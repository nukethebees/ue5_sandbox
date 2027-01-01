#pragma once
#include <ioj/levels/authoring/level_inputs.h>
#include <ioj/strings.h>

#include <string>
#include <string_view>

namespace ioj::levels::authoring {
[[nodiscard]] auto emit_editable_level_source(std::string_view scene_path) -> std::string;
[[nodiscard]] auto emit_editor_level_source(LevelInput const& level, Strings const& strings)
    -> std::string;
}
