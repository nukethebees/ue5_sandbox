#include <lispb/source_loader.h>

#include "schema_parser.h"

#include <lispb/compiler_storage.h>
#include <lispb/diagnostics.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/schema_version.h>
#include <lispb/schema/declarations/type_registry.h>
#include <lispb/strings.h>
#include <lispb/syntax/fields.h>
#include <lispb/syntax/parser.h>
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

namespace lispb::codegen {
auto load_type_registry(lispb::CompilerStorage& storage, std::filesystem::path const& root)
    -> LoadedTypeRegistry {
    auto& syntax{storage.syntax};
    lispb::Parser parser{syntax};
    LoadedTypeRegistry result{.types = TypeRegistry{storage.registered_types}, .sources = {}};
    auto const file{storage.sources.load(std::filesystem::weakly_canonical(root))};
    auto forms{lispb::expand_source(syntax, file)};
    result.sources.push_back(file);
    SchemaParser schema{syntax};
    for (std::uint32_t index{}; index < forms.count; ++index) {
        auto form{syntax.forms(forms)[index]};
        auto [name, type]{schema.parse_type_definition(form, result.types)};
        if (!result.types.bind(name, type)) {
            parser.fail(form,
                        std::format("duplicate type definition '{}'", syntax.strings().view(name)));
        }
    }
    return result;
}

auto parse_module_source(lispb::CompilerStorage& storage, lispb::SourceFileId const file)
    -> std::vector<ModuleHandle> {
    auto& syntax{storage.syntax};
    SchemaParser parser{syntax};
    std::vector<ModuleHandle> result;
    auto const forms{lispb::expand_source(syntax, file)};
    std::optional<DiagnosticId> first_error;
    for (std::uint32_t index{}; index < forms.count; ++index) {
        auto const form{syntax.forms(forms)[index]};
        try {
            result.push_back(parser.parse_module(storage.declarations, form));
        } catch (lispb::SourceError const& error) {
            if (!first_error) {
                first_error = error.diagnostic();
            }
        }
    }
    if (first_error) {
        throw lispb::SourceError{storage.diagnostics, storage.sources, *first_error};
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
