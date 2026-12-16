#include "level_dsl.h"
#include "logic_dsl.h"
#include "reader_diagnostics.h"
#include <ioj/expected.h>
#include <ioj/files.h>
#include <ioj/levels/authoring/definition_reader.h>
#include <ioj/levels/authoring/level_inputs_reader.h>
#include <ioj/s7/interpreter.h>
#include <ioj/s7/record_constructors.h>
#include <ioj/s7/record_operations.h>
#include <ioj/settings/application_settings_writer.h>
#include <ioj/settings/binding_value_schema.h>
#include <ioj/settings/settings_values_writer.h>

#include <algorithm>
#include <format>
#include <initializer_list>
#include <set>
#include <type_traits>
#include <utility>

namespace ioj::levels::authoring {
namespace {

template <typename T>
void append_record_defaults(std::string& source,
                            std::set<std::string_view>& visited,
                            T const& value) {
    if constexpr (requires { s7::RecordSchema<T>::writable; }) {
        constexpr auto tag{s7::RecordSchema<T>::tag};
        if (!visited.insert(tag).second) {
            return;
        }
        std::string fields;
        s7::RecordWriter<T>::properties(
            value, nullptr, [&](std::string_view, auto const& member, auto const*) {
                using Member = std::remove_cvref_t<decltype(member)>;
                if constexpr (requires { s7::RecordSchema<Member>::writable; }) {
                    Member const defaults{};
                    append_record_defaults(source, visited, defaults);
                    if (s7::equivalent(member, defaults)) {
                        fields += std::format(" (lambda () ({}))", s7::RecordSchema<Member>::tag);
                        return;
                    }
                } else if constexpr (requires { member.ref(); }) {
                    using Value = std::remove_cvref_t<decltype(member.ref())>;
                    if constexpr (requires { s7::RecordSchema<Value>::writable; }) {
                        append_record_defaults(source, visited, Value{});
                    }
                }
                fields += std::format(" (lambda () {})", s7::serialize(member));
            });
        source += std::format("(ioj-set-defaults! :{} (vector{}))\n", tag, fields);
    }
}

}

auto detail::level_dsl_source() -> std::string const& {
    static std::string const source{[] {
        auto result{std::format(R"SCM((begin
{}{}{}(define colour (ioj-constructor :colour #(:hex) #t))
)SCM",
                                s7::record_operations,
                                s7::s7_record_constructors(),
                                logic_dsl_source)};

        std::set<std::string_view> visited;
        append_record_defaults(result, visited, settings::Settings{});
        append_record_defaults(result, visited, ObserverSettings{});
        std::string keys;
        for (auto key : s7::RecordSchema<FlightBindings>::field_names) {
            keys += std::format("{}:{}", keys.empty() ? "" : " ", key);
        }
        result += std::format(
            "(define flight-bindings (ioj-constructor :flight-bindings #({}) #f))\n)", keys);
        return result;
    }()};
    return source;
}

namespace {
template <typename Run>
auto with_interpreter(std::filesystem::path const& file_directory,
                      std::filesystem::path const& library_root,
                      Run run,
                      s7::ModuleInput* module = nullptr)
    -> decltype(run(std::declval<s7::Interpreter&>())) {
    s7::InterpreterOptions options;
    options.script_library_root_utf8 =
        ioj::path_to_utf8(library_root.empty() ? file_directory : library_root);
    if (module) {
        module->imported = false;
    }
    options.module_input = module;
    s7::Interpreter interpreter{std::move(options)};
    auto initialized{interpreter.evaluate(detail::level_dsl_source())};
    if (!initialized) {
        return ioj::err<decltype(run(interpreter))>(std::initializer_list{Diagnostic{
            DiagnosticCode::ScriptEvaluationFailed, "$", std::move(initialized.error())}});
    }
    return run(interpreter);
}

template <typename Result>
auto with_source_path(Result result, std::filesystem::path const& path) -> Result {
    if (!result) {
        for (auto& error : result.error()) {
            if (error.source_path.empty()) {
                error.source_path = path;
            }
        }
    }
    return result;
}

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
    return with_source_path(
        with_interpreter(
            root,
            script_library_root_,
            [&](s7::Interpreter& interpreter) -> CatalogReadResult {
                auto paths{interpreter
                               .import_ast(sources,
                                           ioj::path_to_utf8(root),
                                           ioj::path_to_utf8(full_path.filename()),
                                           "catalog")
                               .and_then([](s7::Ast const& ast) {
                                   return s7::read<CatalogInput>(
                                       s7::Reader{ast}, ast.root, "catalog");
                               })};
                if (!paths) {
                    return ioj::err<CatalogReadResult>(
                        detail::diagnostics(std::move(paths.error())));
                }
                DefinitionStorage<LevelDefinition> levels;
                DefinitionStorage<CampaignDefinition> campaigns;
                for (auto const& path : paths->levels) {
                    read_entry(levels,
                               sources,
                               interpreter,
                               root,
                               path,
                               "level-definition",
                               [](s7::Ast const& ast) { return parse_level(ast, ast.root); });
                }
                for (auto const& path : paths->campaigns) {
                    read_entry(campaigns,
                               sources,
                               interpreter,
                               root,
                               path,
                               "campaign",
                               [](s7::Ast const& ast) { return parse_campaign(ast, ast.root); });
                }
                return ioj::ok<CatalogReadResult>(sources, std::move(levels), std::move(campaigns));
            }),
        full_path);
}

auto DefinitionReader::read_settings_file(std::filesystem::path const& path) const
    -> SettingsReadResult {
    return with_source_path(
        read_script_file(path, "game-settings").and_then([&](s7::Ast const& ast) {
            return parse_settings(ast, ast.root);
        }),
        path);
}

auto DefinitionReader::read_script_file(std::filesystem::path const& path,
                                        char const* export_name,
                                        s7::ModuleInput* module) const
    -> std::expected<s7::Ast, Diagnostics> {
    s7::S7Sources sources;
    return read_script_file(sources, path, export_name, module);
}

auto DefinitionReader::read_script_file(s7::S7Sources& sources,
                                        std::filesystem::path const& path,
                                        char const* export_name,
                                        s7::ModuleInput* module,
                                        s7::S7FileIndex* source) const
    -> std::expected<s7::Ast, Diagnostics> {
    auto const file{std::filesystem::absolute(path)};
    auto const directory{file.parent_path()};
    return with_source_path(with_interpreter(
                                directory,
                                script_library_root_,
                                [&](s7::Interpreter& interpreter) {
                                    return interpreter
                                        .import_ast(sources,
                                                    ioj::path_to_utf8(directory),
                                                    ioj::path_to_utf8(file.filename()),
                                                    export_name,
                                                    source)
                                        .transform_error(detail::diagnostics);
                                },
                                module),
                            path);
}
auto DefinitionReader::read_level_file(std::filesystem::path const& path,
                                       s7::ModuleInput* module) const -> LevelDefinitionReadResult {
    s7::S7Sources sources;
    auto source{s7::S7FileIndex::Invalid};
    return read_level_file(sources, path, source, module);
}

auto DefinitionReader::read_level_file(s7::S7Sources& sources,
                                       std::filesystem::path const& path,
                                       s7::S7FileIndex& source,
                                       s7::ModuleInput* module) const -> LevelDefinitionReadResult {
    return with_source_path(
        read_script_file(sources, path, "level-definition", module, &source)
            .and_then([&](s7::Ast const& ast) { return parse_level(ast, ast.root); }),
        path);
}
}
