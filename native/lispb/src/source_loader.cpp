#include <codegen/source_loader.h>

#include "schema_parser.h"

#include <codegen/schema/declarations.h>
#include <codegen/schema/schema_version.h>
#include <codegen/schema/type_registry.h>
#include <codegen/sexpr/fields.h>
#include <codegen/sexpr/parser.h>
#include <codegen/sexpr/reader.h>
#include <codegen/sexpr/source_error.h>
#include <codegen/sexpr/sources.h>
#include <codegen/sexpr/syntax.h>
#include <codegen/type_registry_loader.h>
#include <lispb/compiler_storage.h>
#include <lispb/diagnostics.h>
#include <lispb/strings.h>

#include <filesystem>
#include <format>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

namespace lispb::codegen {
namespace detail {
namespace {
thread_local ModuleSourceReadHook module_source_read_hook{};
}

auto set_module_source_read_hook_for_testing(ModuleSourceReadHook const hook) noexcept
    -> ModuleSourceReadHook {
    return std::exchange(module_source_read_hook, hook);
}

auto parse_registry_form(sexpr::Parser const& parser,
                         sexpr::FormId form,
                         LoadedTypeRegistry& result) -> std::optional<std::string_view> {
    auto& syntax{parser.syntax()};
    if (syntax.head(form) == "include") {
        sexpr::Fields const include{parser, form, "include", 1};
        include.validate({});
        return parser.text(include.positional(0), "include path");
    }

    auto [name, type]{SchemaParser{syntax}.parse_type_definition(form, result.types)};
    if (!result.types.bind(name, type)) {
        parser.fail(form,
                    std::format("duplicate type definition '{}'", syntax.strings().view(name)));
    }
    result.declarations.emplace(name, form);
    return std::nullopt;
}

} // namespace detail

auto load_type_registry(lispb::CompilerStorage& storage, std::filesystem::path const& root)
    -> LoadedTypeRegistry {
    auto const path{std::filesystem::weakly_canonical(root)};
    return parse_type_registry(storage, storage.sources.load(path));
}

auto parse_type_registry(lispb::CompilerStorage& storage, sexpr::SourceFileId const root)
    -> LoadedTypeRegistry {
    return parse_type_registry(
        storage, root, [&](sexpr::SourceFileId file, std::string_view include) {
            auto const path{std::filesystem::weakly_canonical(
                storage.sources.filesystem_path(file).parent_path() / include)};
            return storage.sources.load(path);
        });
}

auto parse_module_source(lispb::CompilerStorage& storage, sexpr::SourceFileId const file)
    -> LoadedModuleSource {
    auto& syntax{storage.syntax};
    syntax.sources().set_kind(file, sexpr::SourceFileKind::module);
    SchemaParser parser{syntax};
    LoadedModuleSource result{.file = file, .forms = {}, .modules = {}};
    auto const forms{sexpr::read_forms(storage.syntax, file)};
    result.forms = forms;
    std::optional<DiagnosticId> first_error;
    for (auto const form : syntax.forms(forms)) {
        try {
            result.modules.push_back(parser.parse_module(storage.declarations, form));
        } catch (sexpr::SourceError const& error) {
            if (!first_error) {
                first_error = error.diagnostic();
            }
        }
    }
    if (first_error) {
        throw sexpr::SourceError{storage.diagnostics, storage.sources, *first_error};
    }
    return result;
}

auto load_module_source(lispb::CompilerStorage& storage, std::filesystem::path const& path)
    -> LoadedModuleSource {
    auto const file{storage.sources.load(path)};
    if (detail::module_source_read_hook != nullptr) {
        detail::module_source_read_hook(path);
    }
    return parse_module_source(storage, file);
}

auto load_sources(lispb::CompilerStorage& storage,
                  std::filesystem::path const& types_path,
                  std::span<std::filesystem::path const> const module_paths) -> Manifest {
    return load_sources(storage, load_type_registry(storage, types_path), module_paths);
}

auto load_sources(lispb::CompilerStorage& storage,
                  LoadedTypeRegistry const& registry,
                  std::span<std::filesystem::path const> const module_paths) -> Manifest {
    std::vector<ModuleHandle> modules;
    for (auto const& module_path : module_paths) {
        auto source{load_module_source(storage, module_path)};
        modules.insert(modules.end(), source.modules.begin(), source.modules.end());
    }
    return Manifest{
        manifest_schema_version, registry.types, storage.declarations, std::move(modules)};
}

} // namespace lispb::codegen
