#include <ioj/levels/authoring/level_parser.h>

#include "level_processing.h"
#include "reader_diagnostics.h"
#include <ioj/levels/authoring/level_inputs_reader.h>

namespace ioj::levels::authoring {
auto read_level_input(s7::Ast const& ast, s7::NodeIndex root, std::string_view const path)
    -> s7::ReadResult<LevelInput> {
    return s7::read<LevelInput>(s7::Reader{ast}, root, path);
}

auto parse_level(s7::Ast const& ast, s7::NodeIndex root, std::string_view const path)
    -> LevelDefinitionReadResult {
    return read_level_input(ast, root, path)
        .transform_error(detail::diagnostics)
        .and_then(detail::process_level);
}
}
