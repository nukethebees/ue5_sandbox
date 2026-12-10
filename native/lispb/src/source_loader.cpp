#include <codegen/source_loader.h>

#include "schema_parser.h"

#include <codegen/schema/declarations.h>
#include <codegen/schema/schema_version.h>
#include <codegen/schema/type_registry.h>
#include <codegen/sexpr/fields.h>
#include <codegen/sexpr/parser.h>
#include <codegen/sexpr/reader.h>
#include <codegen/sexpr/source_error.h>
#include <codegen/sexpr/source_expansion.h>
#include <codegen/sexpr/source_span.h>
#include <codegen/sexpr/sources.h>
#include <codegen/sexpr/syntax.h>
#include <lispb/compiler_storage.h>
#include <lispb/diagnostics.h>
#include <lispb/strings.h>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <format>
#include <optional>
#include <set>
#include <span>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

namespace lispb::codegen {
auto load_type_registry(lispb::CompilerStorage& storage, std::filesystem::path const& root)
    -> LoadedTypeRegistry {
    auto& syntax{storage.syntax};
    sexpr::Parser parser{syntax};
    LoadedTypeRegistry result{.types = TypeRegistry{storage.registered_types}, .sources = {}};
    auto const file{storage.sources.load(std::filesystem::weakly_canonical(root))};
    auto source{sexpr::expand_source(syntax, file, root, {}, sexpr::IncludeContents::declarations)};
    for (auto const& dependency : source.dependencies) {
        result.sources.push_back(storage.sources.load(dependency));
    }
    SchemaParser schema{syntax};
    for (std::uint32_t index{}; index < source.forms.count; ++index) {
        auto form{syntax.forms(source.forms)[index]};
        auto [name, type]{schema.parse_type_definition(form, result.types)};
        if (!result.types.bind(name, type)) {
            parser.fail(form,
                        std::format("duplicate type definition '{}'", syntax.strings().view(name)));
        }
    }
    return result;
}

auto parse_module_source(lispb::CompilerStorage& storage, sexpr::SourceFileId const file)
    -> std::vector<ModuleHandle> {
    auto& syntax{storage.syntax};
    SchemaParser parser{syntax};
    std::vector<ModuleHandle> result;
    auto const forms{
        sexpr::expand_source(syntax, file, storage.sources.filesystem_path(file)).forms};
    std::optional<DiagnosticId> first_error;
    for (std::uint32_t index{}; index < forms.count; ++index) {
        auto const form{syntax.forms(forms)[index]};
        try {
            result.push_back(parser.parse_module(storage.declarations, form));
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
        modules.append_range(parse_module_source(storage, storage.sources.load(module_path)));
    }
    return Manifest{
        manifest_schema_version, registry.types, storage.declarations, std::move(modules)};
}

} // namespace lispb::codegen
