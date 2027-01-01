#pragma once
#include <ioj/levels/level_definition.h>
#include <ioj/s7/ast.h>
#include <ioj/strings.h>

namespace ioj::levels::authoring {
struct LevelInput;

[[nodiscard]] auto read_level_input(s7::Ast const& ast, s7::NodeIndex root, Strings& strings)
    -> LevelInput;

// Parse and verify components before constructing a trusted definition.
// Explicit entity names belong to strings. Unnamed entities keep an empty ID.
// The root must be a valid node index in ast.
[[nodiscard]] auto parse_level(s7::Ast const& ast, s7::NodeIndex root, Strings& strings)
    -> LevelDefinition;
}
