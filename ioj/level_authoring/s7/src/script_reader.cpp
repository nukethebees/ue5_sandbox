#include "reader_diagnostics.h"
#include <ioj/expected.h>
#include <ioj/files.h>
#include <ioj/levels/authoring/campaign_parser.h>
#include <ioj/levels/authoring/definition_reader.h>
#include <ioj/levels/authoring/level_inputs_reader.h>
#include <ioj/levels/authoring/level_parser.h>
#include <ioj/s7/interpreter.h>

#include <algorithm>
#include <utility>

namespace ioj::levels::authoring {
namespace {
template <typename Definition, typename Decode>
void read_entry(DefinitionStorage<Definition>& storage,
                s7::S7Sources& sources,
                s7::Interpreter& interpreter,
                std::filesystem::path const& root,
                s7::ReadResult<std::string> const& path,
                char const* export_name,
                Decode decode) {
    auto source{s7::S7FileIndex::Invalid};
    if (!path) {
        storage.append(source, std::unexpected{detail::diagnostics(path.error())});
        return;
    }
    auto const relative{std::filesystem::path{std::u8string{path->begin(), path->end()}}};
    if (relative.empty() || relative.has_root_path() ||
        std::ranges::any_of(relative, [](auto const& part) { return part == ".."; })) {
        storage.append(source,
                       std::unexpected{Diagnostics{
                           Diagnostic{DiagnosticCode::InvalidType,
                                      "path",
                                      "Definition paths must be relative to the root directory"}}});
        return;
    }

    auto result{
        interpreter.import_ast(sources, ioj::path_to_utf8(root), *path, export_name, &source)
            .transform_error(detail::diagnostics)
            .and_then(decode)};
    storage.append(source,
                   with_source_path(std::move(result),
                                    source == s7::S7FileIndex::Invalid ? root / relative
                                                                       : sources.path(source)));
}

}

DefinitionReader::DefinitionReader(std::filesystem::path script_library_root)
    : script_library_root_{std::move(script_library_root)} {}

auto DefinitionReader::for_level(std::filesystem::path const& file) -> DefinitionReader {
    return DefinitionReader{std::filesystem::absolute(file).parent_path().parent_path()};
}

auto DefinitionReader::read_root_file(s7::S7Sources& sources,
                                      std::filesystem::path const& path) const
    -> CatalogReadResult {
    auto const full_path{std::filesystem::absolute(path)};
    auto const root{full_path.parent_path()};
    s7::Interpreter interpreter{{.script_library_root_utf8 = path_to_utf8(
                                     script_library_root_.empty() ? root : script_library_root_)}};
    auto paths{interpreter
                   .import_ast(sources,
                               ioj::path_to_utf8(root),
                               ioj::path_to_utf8(full_path.filename()),
                               "catalog")
                   .and_then([](s7::Ast const& ast) {
                       return s7::read<CatalogInput>(s7::Reader{ast}, ast.root, "catalog");
                   })};
    if (!paths) {
        return with_source_path(
            ioj::err<CatalogReadResult>(detail::diagnostics(std::move(paths.error()))), full_path);
    }
    DefinitionStorage<LevelDefinition> levels;
    DefinitionStorage<CampaignDefinition> campaigns;
    for (auto const& path : paths->levels) {
        read_entry(
            levels, sources, interpreter, root, path, "level-definition", [](s7::Ast const& ast) {
                return parse_level(ast, ast.root);
            });
    }
    for (auto const& path : paths->campaigns) {
        read_entry(campaigns, sources, interpreter, root, path, "campaign", [](s7::Ast const& ast) {
            return parse_campaign(ast, ast.root);
        });
    }
    return ioj::ok<CatalogReadResult>(sources, std::move(levels), std::move(campaigns));
}

auto DefinitionReader::read_script_file(s7::S7Sources& sources,
                                        std::filesystem::path const& path,
                                        char const* export_name,
                                        s7::ModuleInput* module,
                                        s7::S7FileIndex* source) const
    -> std::expected<s7::Ast, Diagnostics> {
    auto const file{std::filesystem::absolute(path)};
    auto const directory{file.parent_path()};
    if (module) {
        module->imported = false;
    }
    s7::Interpreter interpreter{
        {.script_library_root_utf8 =
             path_to_utf8(script_library_root_.empty() ? directory : script_library_root_),
         .module_input = module}};
    return with_source_path(interpreter
                                .import_ast(sources,
                                            path_to_utf8(directory),
                                            path_to_utf8(file.filename()),
                                            export_name,
                                            source)
                                .transform_error(detail::diagnostics),
                            path);
}
}
