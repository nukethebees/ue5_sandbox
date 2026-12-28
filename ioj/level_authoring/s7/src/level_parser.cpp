#include <ioj/levels/authoring/level_parser.h>

#include "level_processing.h"
#include "reader_diagnostics.h"
#include <ioj/levels/authoring/level_inputs_reader.h>
#include <ioj/levels/configuration_validation.h>
#include <ioj/s7/reader.h>

#include <expected>
#include <utility>

namespace ioj::levels::authoring {
auto read_level_input(s7::Ast const& ast, s7::NodeIndex root, std::string_view const path)
    -> s7::ReadResult<LevelInput> {
    auto input{s7::read<LevelInput>(ast, root, path)};
    if (!input) {
        return input;
    }

    Diagnostics errors;
    validate_configuration(input->settings, s7::field_path(path, "settings"), errors);
    if (!errors.empty()) {
        s7::AstDiagnostics diagnostics;
        diagnostics.reserve(errors.size());
        for (auto& error : errors) {
            diagnostics.emplace_back(s7::AstErrorCode::InvalidNumber,
                                     std::move(error.node_path),
                                     std::move(error.message));
        }
        return std::unexpected{std::move(diagnostics)};
    }

    return input;
}

auto parse_level(s7::Ast const& ast, s7::NodeIndex root, std::string_view const path)
    -> LevelDefinitionReadResult {
    return read_level_input(ast, root, path)
        .transform_error(detail::diagnostics)
        .and_then(detail::process_level);
}
}
