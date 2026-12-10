#include <codegen/source_loader.h>

#include "schema_parser.h"

#include <codegen/schema/declarations.h>
#include <codegen/schema/schema_version.h>
#include <codegen/schema/type_registry.h>
#include <codegen/sexpr/fields.h>
#include <codegen/sexpr/parser.h>
#include <codegen/sexpr/reader.h>
#include <codegen/sexpr/source_error.h>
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
namespace {
auto parse_registry_form(sexpr::Parser const& parser, sexpr::FormId form, TypeRegistry& types)
    -> std::optional<std::string_view> {
    auto& syntax{parser.syntax()};
    if (syntax.head(form) == "include") {
        sexpr::Fields const include{parser, form, "include", 1};
        include.validate({});
        return parser.text(include.positional(0), "include path");
    }

    auto [name, type]{SchemaParser{syntax}.parse_type_definition(form, types)};
    if (!types.bind(name, type)) {
        parser.fail(form,
                    std::format("duplicate type definition '{}'", syntax.strings().view(name)));
    }
    return std::nullopt;
}

}

auto load_type_registry(lispb::CompilerStorage& storage, std::filesystem::path const& root)
    -> LoadedTypeRegistry {
    auto& syntax{storage.syntax};
    sexpr::Parser const parser{syntax};
    LoadedTypeRegistry result{.types = TypeRegistry{storage.registered_types}, .sources = {}};
    std::set<sexpr::SourceFileId> loaded;
    std::vector<sexpr::SourceFileId> active;
    auto parse = [&](auto&& self, sexpr::SourceFileId const file) -> void {
        if (std::ranges::contains(active, file)) {
            sexpr::SourceSpan span{};
            span.file = file;
            storage.diagnostics.fail(
                syntax.sources(),
                span,
                std::format("Cyclic type registry include: {}", storage.sources.path(file)));
        }
        if (!loaded.insert(file).second) {
            return;
        }

        active.push_back(file);
        auto const forms{sexpr::read_forms(syntax, file)};
        result.sources.push_back(file);
        for (std::uint32_t index{}; index < forms.count; ++index) {
            auto const form{syntax.forms(forms)[index]};
            auto const include{parse_registry_form(parser, form, result.types)};
            if (!include) {
                continue;
            }

            try {
                auto const path{std::filesystem::weakly_canonical(
                    storage.sources.filesystem_path(file).parent_path() / *include)};
                self(self, storage.sources.load(path));
            } catch (sexpr::SourceError const&) {
                throw;
            } catch (std::runtime_error const& error) {
                parser.fail(form, error.what());
            } catch (std::invalid_argument const& error) {
                parser.fail(form, error.what());
            }
        }

        active.pop_back();
    };
    parse(parse, storage.sources.load(std::filesystem::weakly_canonical(root)));
    return result;
}

auto parse_module_source(lispb::CompilerStorage& storage, sexpr::SourceFileId const file)
    -> std::vector<ModuleHandle> {
    auto& syntax{storage.syntax};
    SchemaParser parser{syntax};
    std::vector<ModuleHandle> result;
    auto const forms{sexpr::read_forms(storage.syntax, file)};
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
