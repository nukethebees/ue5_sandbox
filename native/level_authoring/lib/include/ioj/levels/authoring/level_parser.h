#pragma once
#include <ioj/levels/level_definition.h>
#include <ioj/s7/ast_result.h>

#include <string_view>

namespace ioj::levels::authoring {
struct LevelInput;

using LevelDefinitionReadResult = std::expected<LevelDefinition, Diagnostics>;
[[nodiscard]] auto read_level_input(s7::Ast const& ast,
                                    s7::NodeIndex root,
                                    std::string_view path = "level") -> s7::ReadResult<LevelInput>;
void assign_generated_entity_ids(LevelInput& input);

// Parse and verify components before constructing a trusted definition.
// Resolve omitted entity IDs within this level and default omitted rotations to zero.
// The root must be a valid node index in ast.
[[nodiscard]] auto parse_level(s7::Ast const& ast,
                               s7::NodeIndex root,
                               std::string_view path = "level") -> LevelDefinitionReadResult;
}
