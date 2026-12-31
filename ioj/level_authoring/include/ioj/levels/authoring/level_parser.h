#pragma once
#include <ioj/levels/level_definition.h>
#include <ioj/s7/ast.h>

namespace ioj::levels::authoring {
struct LevelInput;

[[nodiscard]] auto read_level_input(s7::Ast const& ast, s7::NodeIndex root) -> LevelInput;

// Parse and verify components before constructing a trusted definition.
// Resolve omitted entity IDs within this level and default omitted rotations to zero.
// The root must be a valid node index in ast.
[[nodiscard]] auto parse_level(s7::Ast const& ast, s7::NodeIndex root) -> LevelDefinition;
}
