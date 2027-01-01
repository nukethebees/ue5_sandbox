#include <ioj/levels/authoring/level_parser.h>

#include "level_processing.h"
#include <ioj/levels/authoring/level_inputs_reader.h>
#include <ioj/levels/configuration_validation.h>
#include <ioj/s7/reader.h>
#include <ioj/strings.h>

#include <utility>

namespace ioj::levels::authoring {
namespace {
auto decode_level(s7::Ast const& ast, s7::NodeIndex root, Strings& strings) -> LevelInput {
    auto input{s7::read<LevelInput>(ast, root, s7::ReadMode::Create, strings)};
    validate_configuration(input.settings);
    return input;
}
}

auto read_level_input(s7::Ast const& ast, s7::NodeIndex root, Strings& strings) -> LevelInput {
    auto input{decode_level(ast, root, strings)};
    validate_minefield_radii(input.minefields);
    return input;
}

auto parse_level(s7::Ast const& ast, s7::NodeIndex root, Strings& strings) -> LevelDefinition {
    return detail::process_level(decode_level(ast, root, strings));
}
}
