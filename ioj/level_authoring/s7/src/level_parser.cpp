#include <ioj/levels/authoring/level_parser.h>

#include "level_processing.h"
#include "reader_diagnostics.h"
#include <ioj/levels/authoring/level_inputs_reader.h>
#include <ioj/levels/configuration_validation.h>
#include <ioj/s7/reader.h>

#include <expected>
#include <string>
#include <utility>

namespace ioj::levels::authoring {
namespace {
auto decode_level(s7::Ast const& ast,
                  s7::NodeIndex root,
                  std::string_view path,
                  bool validate_placement) -> s7::ReadResult<LevelInput> {
    auto input{s7::read<LevelInput>(ast, root, path)};
    if (!input) {
        return input;
    }

    Diagnostics diagnostics;
    validate_configuration(input->settings, s7::field_path(path, "settings"), diagnostics);
    if (validate_placement) {
        validate_minefield_radii(
            input->minefields, s7::field_path(path, "minefields"), diagnostics);
    }

    if (!diagnostics.errors.empty()) {
        s7::AstDiagnostics ast_errors;
        ast_errors.reserve(diagnostics.errors.size());
        for (auto const& error : diagnostics.errors) {
            ast_errors.emplace_back(s7::AstErrorCode::InvalidNumber,
                                    std::string{diagnostics.strings.view(error.node_path)},
                                    std::string{diagnostics.strings.view(error.message)});
        }

        return std::unexpected{std::move(ast_errors)};
    }

    return input;
}
}

auto read_level_input(s7::Ast const& ast, s7::NodeIndex root, std::string_view const path)
    -> s7::ReadResult<LevelInput> {
    // Editor input can reach placement without passing through LevelDefinition::make.
    return decode_level(ast, root, path, true);
}

auto parse_level(s7::Ast const& ast, s7::NodeIndex root, std::string_view const path)
    -> LevelDefinitionReadResult {
    return decode_level(ast, root, path, false)
        .transform_error(detail::diagnostics)
        .and_then(detail::process_level);
}
}
