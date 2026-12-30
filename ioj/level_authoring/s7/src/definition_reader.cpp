#include <ioj/levels/authoring/definition_reader.h>

#include "reader_diagnostics.h"
#include <ioj/expected.h>
#include <ioj/files.h>
#include <ioj/levels/authoring/campaign_parser.h>
#include <ioj/levels/authoring/level_inputs_reader.h>
#include <ioj/levels/authoring/level_parser.h>
#include <ioj/paths.h>
#include <ioj/s7/interpreter.h>

#include <format>
#include <utility>

namespace ioj::levels::authoring {
namespace {
auto resolution_failure(std::string_view path, FileError error) -> std::unexpected<Diagnostics> {
    Diagnostics diagnostics;
    diagnostics.add(DiagnosticCode::FileOpenFailed,
                    "$",
                    std::format("{} failed (Windows error {})", error.operation, error.code));
    attach_source_path(diagnostics, path);
    return std::unexpected{std::move(diagnostics)};
}

auto relative_entry(std::string_view path) noexcept -> bool {
    if (path.empty() || path.starts_with('/') || path.starts_with('\\') || path.contains(':')) {
        return false;
    }

    for (;;) {
        auto const end{path.find_first_of("/\\")};
        if (path.substr(0, end) == "..") {
            return false;
        }

        if (end == std::string_view::npos) {
            return true;
        }
        path.remove_prefix(end + 1);
    }
}

template <typename Definition, typename Decode>
void read_entry(DefinitionStorage<Definition>& storage,
                s7::S7Sources& sources,
                s7::Interpreter& interpreter,
                std::string_view root,
                s7::ReadResult<std::string> const& path,
                char const* export_name,
                Decode decode) {
    auto source{s7::S7FileIndex::Invalid};
    if (!path) {
        storage.append(source, std::unexpected{detail::diagnostics(path.error())});
        return;
    }

    if (!relative_entry(*path)) {
        Diagnostics diagnostics;
        diagnostics.add(DiagnosticCode::InvalidType,
                        "path",
                        "Definition paths must be relative to the root directory");
        storage.append(source, std::unexpected{std::move(diagnostics)});
        return;
    }

    auto result{interpreter.import_ast(sources, root, *path, export_name, &source)
                    .transform_error(detail::diagnostics)
                    .and_then(decode)};
    FrameArray<char> label;
    storage.append(source,
                   with_source_path(std::move(result),
                                    source == s7::S7FileIndex::Invalid
                                        ? paths::join(root, *path, label)
                                        : sources.path(source)));
}

}

auto read_root_file(s7::S7Sources& sources,
                    std::string_view path,
                    std::optional<std::string_view> script_root) -> CatalogReadResult {
    FrameArray<char> absolute;
    auto const full_path{absolute_path(path, absolute)};
    if (!full_path) {
        return resolution_failure(path, full_path.error());
    }

    auto const root{paths::parent(*full_path)};
    s7::Interpreter interpreter{{.script_library_root_utf8 = script_root.value_or(root)}};
    auto source{s7::S7FileIndex::Invalid};
    auto catalog{
        interpreter.import_ast(sources, root, paths::filename(*full_path), "catalog", &source)
            .and_then([](s7::Ast const& ast) {
                return s7::read<CatalogInput>(ast, ast.root, "catalog");
            })};
    if (!catalog) {
        return with_source_path(ioj::err<CatalogReadResult>(detail::diagnostics(catalog.error())),
                                source == s7::S7FileIndex::Invalid ? *full_path
                                                                   : sources.path(source));
    }
    DefinitionStorage<LevelDefinition> levels;
    DefinitionStorage<CampaignDefinition> campaigns;
    for (auto const& entry : catalog->levels) {
        read_entry(
            levels, sources, interpreter, root, entry, "level-definition", [](s7::Ast const& ast) {
                return parse_level(ast, ast.root);
            });
    }
    for (auto const& entry : catalog->campaigns) {
        read_entry(
            campaigns, sources, interpreter, root, entry, "campaign", [](s7::Ast const& ast) {
                return parse_campaign(ast, ast.root);
            });
    }
    return ioj::ok<CatalogReadResult>(sources, std::move(levels), std::move(campaigns));
}

auto read_script_file(s7::S7Sources& sources,
                      std::string_view path,
                      std::optional<std::string_view> script_root,
                      char const* export_name,
                      s7::ModuleInput* module,
                      s7::S7FileIndex* source) -> std::expected<s7::Ast, Diagnostics> {
    if (module) {
        module->imported = false;
    }
    s7::S7FileIndex local{};
    auto& captured{source ? *source : local};
    captured = s7::S7FileIndex::Invalid;

    FrameArray<char> absolute;
    auto const file{absolute_path(path, absolute)};
    if (!file) {
        return resolution_failure(path, file.error());
    }

    auto const directory{paths::parent(*file)};
    s7::Interpreter interpreter{
        {.script_library_root_utf8 = script_root.value_or(paths::parent(directory)),
         .module_input = module}};
    auto result{
        interpreter.import_ast(sources, directory, paths::filename(*file), export_name, &captured)
            .transform_error(detail::diagnostics)};

    return with_source_path(std::move(result),
                            captured == s7::S7FileIndex::Invalid ? *file : sources.path(captured));
}
}
