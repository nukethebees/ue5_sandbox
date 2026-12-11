#include "level_dsl.h"
#include "logic_dsl.h"
#include "reader_diagnostics.h"
#include <ioj/expected.h>
#include <ioj/files.h>
#include <ioj/levels/authoring/definition_reader.h>
#include <ioj/levels/authoring/level_inputs_reader.h>
#include <ioj/s7/ast_limits.h>
#include <ioj/s7/interpreter.h>
#include <ioj/s7/record_constructors.h>
#include <ioj/s7/record_operations.h>
#include <ioj/settings/application_settings_writer.h>
#include <ioj/settings/binding_value_schema.h>
#include <ioj/settings/settings_values_writer.h>

#include <algorithm>
#include <concepts>
#include <format>
#include <initializer_list>
#include <set>
#include <string_view>
#include <type_traits>
#include <utility>

namespace ioj::levels::authoring {
namespace {

auto ast_limits(std::filesystem::path const& file, std::string_view export_name)
    -> s7::AstLimits {
    s7::AstLimits limits;
    auto const level_directory{file.parent_path()};
    if (export_name == "level-definition" && file.filename() == "SixFactionStress.scm" &&
        level_directory.filename() == "SixFactionStress" &&
        level_directory.parent_path().filename() == "LevelScripts") {
        limits.max_nodes = 5'000'000;
        limits.max_child_indices = limits.max_nodes;
    }

    return limits;
}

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
(define (relationship-pairs relation pairs)
  (map (lambda (pair)
         (if (= (length pair) 2)
             (team-pair :first (car pair) :second (cadr pair) :relation relation)
             (error 'invalid-team-pair "Expected a pair of teams" pair)))
       pairs))
(define (friends . pairs) (relationship-pairs 'friendly pairs))
(define (enemies . pairs) (relationship-pairs 'hostile pairs))
(define (neutral . pairs) (relationship-pairs 'neutral pairs))
(define (team-relationships . groups) (apply append groups))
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
auto read_entry(s7::Interpreter& interpreter,
                std::filesystem::path const& root,
                s7::ReadResult<std::string> const& path,
                char const* export_name,
                Decode decode) -> DefinitionEntry<Definition> {
    if (!path) {
        return {.definition =
                    ioj::err<DefinitionReadResult<Definition>>(detail::diagnostics(path.error()))};
    }
    auto const relative{std::filesystem::path{std::u8string{path->begin(), path->end()}}};
    if (relative.empty() || relative.has_root_path() ||
        std::ranges::any_of(relative, [](auto const& part) { return part == ".."; })) {
        return {.definition = ioj::err<DefinitionReadResult<Definition>>(std::initializer_list{
                    Diagnostic{DiagnosticCode::InvalidType,
                               "path",
                               "Definition paths must be relative to the root directory"}})};
    }
    auto file{root / relative};
    std::string source;
    auto result{interpreter
                    .import_ast(ioj::path_to_utf8(root),
                                *path,
                                export_name,
                                std::same_as<Definition, LevelDefinition> ? &source : nullptr,
                                ast_limits(file, export_name))
                    .transform_error(detail::diagnostics)
                    .and_then(decode)};
    auto definition{with_source_path(std::move(result), file)};
    return {std::move(file), std::move(definition), std::move(source)};
}

}

DefinitionReader::DefinitionReader(std::filesystem::path script_library_root)
    : script_library_root_{std::move(script_library_root)} {}

auto DefinitionReader::for_level(std::filesystem::path const& file) -> DefinitionReader {
    return DefinitionReader{std::filesystem::absolute(file).parent_path().parent_path()};
}

auto DefinitionReader::read_root_file(std::filesystem::path const& path) const
    -> CatalogReadResult {
    auto const full_path{std::filesystem::absolute(path)};
    auto const root{full_path.parent_path()};
    return with_source_path(
        with_interpreter(
            root,
            script_library_root_,
            [&](s7::Interpreter& interpreter) -> CatalogReadResult {
                auto paths{interpreter
                               .import_ast(ioj::path_to_utf8(root),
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
                std::vector<DefinitionEntry<LevelDefinition>> levels;
                std::vector<DefinitionEntry<CampaignDefinition>> campaigns;
                for (auto const& path : paths->levels) {
                    levels.push_back(read_entry<LevelDefinition>(
                        interpreter, root, path, "level-definition", [](s7::Ast const& ast) {
                            return parse_level(ast, ast.root);
                        }));
                }
                for (auto const& path : paths->campaigns) {
                    campaigns.push_back(read_entry<CampaignDefinition>(
                        interpreter, root, path, "campaign", [](s7::Ast const& ast) {
                            return parse_campaign(ast, ast.root);
                        }));
                }
                return ioj::ok<CatalogReadResult>(std::move(levels), std::move(campaigns));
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
    auto const file{std::filesystem::absolute(path)};
    auto const directory{file.parent_path()};
    return with_source_path(with_interpreter(
                                directory,
                                script_library_root_,
                                [&](s7::Interpreter& interpreter) {
                                    return interpreter
                                        .import_ast(ioj::path_to_utf8(directory),
                                                    ioj::path_to_utf8(file.filename()),
                                                    export_name,
                                                    nullptr,
                                                    ast_limits(file, export_name))
                                        .transform_error(detail::diagnostics);
                                },
                                module),
                            path);
}
auto DefinitionReader::read_level_file(std::filesystem::path const& path,
                                       s7::ModuleInput* module) const -> LevelDefinitionReadResult {
    return with_source_path(
        read_script_file(path, "level-definition", module).and_then([&](s7::Ast const& ast) {
            return parse_level(ast, ast.root);
        }),
        path);
}
}
