#include <ioj/levels/authoring/level_parser.h>

#include "level_processing.h"
#include <ioj/levels/authoring/level_inputs_reader.h>
#include <ioj/levels/configuration_validation.h>
#include <ioj/s7/reader.h>

#include <utility>

namespace ioj::levels::authoring {
namespace {
auto decode_level(s7::Ast const& ast, s7::NodeIndex root) -> LevelInput {
    auto input{s7::read<LevelInput>(ast, root)};
    validate_configuration(input.settings);
    return input;
}
}

auto read_level_input(s7::Ast const& ast, s7::NodeIndex root) -> LevelInput {
    auto input{decode_level(ast, root)};
    validate_minefield_radii(input.minefields);
    return input;
}

auto parse_level(s7::Ast const& ast, s7::NodeIndex root) -> LevelDefinition {
    return detail::process_level(decode_level(ast, root));
}
}
