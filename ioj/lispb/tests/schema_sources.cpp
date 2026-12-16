#include "schema_sources.h"

#include "../src/schema_analysis.h"

#include <lispb/compiler.h>
#include <lispb/diagnostics.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/schema_version.h>
#include <lispb/schema/declarations/type_registry.h>
#include <lispb/strings.h>
#include <lispb/syntax/evaluator.h>
#include <lispb/syntax/forms.h>
#include <lispb/syntax/reader.h>
#include <lispb/syntax/source_error.h>
#include <lispb/syntax/source_span.h>
#include <lispb/syntax/sources.h>
#include <lispb/syntax/tokens.h>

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

namespace lispb {
auto load_type_registry(lispb::Compiler& compiler, std::filesystem::path const& root)
    -> LoadedTypeRegistry {
    auto& sources{compiler.sources()};
    auto& tokens{compiler.tokens()};
    auto& forms{compiler.forms()};
    Evaluator evaluator;
    LoadedTypeRegistry result{.types = TypeRegistry{compiler.registered_types()}, .sources = {}};
    auto const file{sources.load(std::filesystem::weakly_canonical(root))};
    auto roots{lispb::expand_source(sources, tokens, forms, evaluator, file)};
    result.sources.push_back(file);
    SchemaAnalyzer schema;
    for (std::uint32_t index{}; index < roots.count; ++index) {
        auto form{forms.items(roots)[index]};
        auto [name, type]{
            schema.analyze_type_definition(sources, tokens, forms, evaluator, form, result.types)};
        if (!result.types.bind(name, type)) {
            forms.fail(sources,
                       tokens,
                       form,
                       std::format("duplicate type definition '{}'", sources.strings().view(name)));
        }
    }
    return result;
}

auto analyze_module_source(lispb::Compiler& compiler, lispb::SourceFileId const file)
    -> std::vector<ModuleHandle> {
    auto& sources{compiler.sources()};
    auto& tokens{compiler.tokens()};
    auto& forms{compiler.forms()};
    Evaluator evaluator;
    SchemaAnalyzer schema;
    std::vector<ModuleHandle> result;
    auto const roots{lispb::expand_source(sources, tokens, forms, evaluator, file)};
    std::optional<DiagnosticId> first_error;
    for (std::uint32_t index{}; index < roots.count; ++index) {
        auto const form{forms.items(roots)[index]};
        try {
            result.push_back(schema.analyze_module(
                sources, tokens, forms, evaluator, compiler.declarations(), form));
        } catch (lispb::SourceError const& error) {
            if (!first_error) {
                first_error = error.diagnostic();
            }
        }
    }
    if (first_error) {
        throw lispb::SourceError{compiler.diagnostics(), compiler.sources(), *first_error};
    }
    return result;
}

auto load_sources(lispb::Compiler& compiler,
                  std::filesystem::path const& types_path,
                  std::span<std::filesystem::path const> const module_paths) -> Manifest {
    return load_sources(compiler, load_type_registry(compiler, types_path), module_paths);
}

auto load_sources(lispb::Compiler& compiler,
                  LoadedTypeRegistry const& registry,
                  std::span<std::filesystem::path const> const module_paths) -> Manifest {
    std::vector<ModuleHandle> modules;
    for (auto const& module_path : module_paths) {
        modules.append_range(analyze_module_source(compiler, compiler.sources().load(module_path)));
    }
    return Manifest{
        manifest_schema_version, registry.types, compiler.declarations(), std::move(modules)};
}

} // namespace lispb
