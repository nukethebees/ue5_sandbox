#include "schema_sources.h"

#include "../src/schema_analysis.h"

#include <lispb/compiler.h>
#include <lispb/diagnostics.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/schema_version.h>
#include <lispb/schema/declarations/type_registry.h>
#include <lispb/strings.h>
#include <lispb/syntax/fields.h>
#include <lispb/syntax/reader.h>
#include <lispb/syntax/source_error.h>
#include <lispb/syntax/source_span.h>
#include <lispb/syntax/sources.h>
#include <lispb/syntax/syntax.h>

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
    auto& syntax{compiler.syntax()};
    LoadedTypeRegistry result{.types = TypeRegistry{compiler.registered_types()}, .sources = {}};
    auto const file{compiler.sources().load(std::filesystem::weakly_canonical(root))};
    auto forms{lispb::expand_source(syntax, file)};
    result.sources.push_back(file);
    SchemaAnalyzer schema{syntax};
    for (std::uint32_t index{}; index < forms.count; ++index) {
        auto form{syntax.forms(forms)[index]};
        auto [name, type]{schema.analyze_type_definition(form, result.types)};
        if (!result.types.bind(name, type)) {
            syntax.fail(form,
                        std::format("duplicate type definition '{}'", syntax.strings().view(name)));
        }
    }
    return result;
}

auto analyze_module_source(lispb::Compiler& compiler, lispb::SourceFileId const file)
    -> std::vector<ModuleHandle> {
    auto& syntax{compiler.syntax()};
    SchemaAnalyzer schema{syntax};
    std::vector<ModuleHandle> result;
    auto const forms{lispb::expand_source(syntax, file)};
    std::optional<DiagnosticId> first_error;
    for (std::uint32_t index{}; index < forms.count; ++index) {
        auto const form{syntax.forms(forms)[index]};
        try {
            result.push_back(schema.analyze_module(compiler.declarations(), form));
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
