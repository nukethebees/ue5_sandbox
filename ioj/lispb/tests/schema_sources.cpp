#include "schema_sources.h"

#include "../src/compiler_stages.h"
#include "../src/schema_analysis.h"
#include "test_context.h"

#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/project.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/schema_version.h>
#include <lispb/schema/declarations/type_registry.h>
#include <lispb/strings.h>
#include <lispb/syntax/evaluator.h>
#include <lispb/syntax/forms.h>
#include <lispb/syntax/reader.h>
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
#include <string_view>
#include <utility>
#include <vector>

namespace lispb {
auto load_type_registry(lispb::TestContext& compiler, std::filesystem::path const& root)
    -> ErrorOr<LoadedTypeRegistry> {
    using Result = ErrorOr<LoadedTypeRegistry>;

    auto& sources{compiler.sources};
    auto& tokens{compiler.tokens};
    auto& forms{compiler.forms};
    Evaluator evaluator;
    LoadedTypeRegistry result{.types = TypeRegistry{compiler.registered_types}, .sources = {}};
    auto load_result{sources.load(compiler.diagnostics, std::filesystem::weakly_canonical(root))};
    RETURN_IF_ERROR(load_result);
    auto const file{(*load_result)};
    auto roots_result{
        lispb::expand_source(compiler.diagnostics, sources, tokens, forms, evaluator, file)};
    RETURN_IF_ERROR(roots_result);
    auto roots{(*roots_result)};
    result.sources.push_back(file);
    SchemaAnalyzer schema{
        compiler.diagnostics, sources, tokens, forms, evaluator, compiler.declarations};
    for (std::uint32_t index{}; index < roots.count; ++index) {
        auto form{forms.items(roots)[index]};
        auto analyze_type_definition_result{schema.analyze_type_definition(form, result.types)};
        RETURN_IF_ERROR(analyze_type_definition_result);
        auto [name, type]{(*analyze_type_definition_result)};
        if (!result.types.bind(name, type)) {
            return err<Result>(compiler.diagnostics.add<DiagnosticKind::duplicate_registry_type>(
                forms.token_span(tokens, form)));
        }
    }
    return ok<Result>(result);
}

auto analyze_module_source(lispb::TestContext& compiler, lispb::SourceFileId const file)
    -> ErrorOr<std::vector<ModuleHandle>> {
    using Result = ErrorOr<std::vector<ModuleHandle>>;

    auto& sources{compiler.sources};
    auto& tokens{compiler.tokens};
    auto& forms{compiler.forms};
    Evaluator evaluator;
    SchemaAnalyzer schema{
        compiler.diagnostics, sources, tokens, forms, evaluator, compiler.declarations};
    std::vector<ModuleHandle> result;
    auto roots_result{
        lispb::expand_source(compiler.diagnostics, sources, tokens, forms, evaluator, file)};
    RETURN_IF_ERROR(roots_result);
    auto const roots{(*roots_result)};
    DiagnosticId first_error{};
    for (auto form : forms.items(roots)) {
        auto module{schema.analyze_module(form)};
        if (module) {
            result.push_back(*module);
        } else if (!first_error.value) {
            first_error = module.error();
        }
    }
    if (first_error.value) {
        return err<Result>(FailureId::make(first_error));
    }
    return ok<Result>(std::move(result));
}

auto load_sources(lispb::TestContext& compiler,
                  std::filesystem::path const& types_path,
                  std::span<std::filesystem::path const> const module_paths) -> ErrorOr<Manifest> {
    using Result = ErrorOr<Manifest>;

    auto load_type_registry_result{load_type_registry(compiler, types_path)};
    RETURN_IF_ERROR(load_type_registry_result);
    return load_sources(compiler, (*load_type_registry_result), module_paths);
}

auto load_sources(lispb::TestContext& compiler,
                  LoadedTypeRegistry const& registry,
                  std::span<std::filesystem::path const> const module_paths) -> ErrorOr<Manifest> {
    using Result = ErrorOr<Manifest>;

    std::vector<ModuleHandle> modules;
    for (auto const& module_path : module_paths) {
        auto load_result{compiler.sources.load(compiler.diagnostics, module_path)};
        RETURN_IF_ERROR(load_result);
        auto analyze_module_source_result{analyze_module_source(compiler, (*load_result))};
        RETURN_IF_ERROR(analyze_module_source_result);
        modules.append_range(std::move(*analyze_module_source_result));
    }
    return ok<Result>(Manifest{
        manifest_schema_version, registry.types, compiler.declarations, std::move(modules)});
}

} // namespace lispb

namespace lispb {
auto resolve_test_project(TestContext& ctx, Project const& project, ProjectModuleId target)
    -> ErrorOr<schema::TypeGraph> {
    using Result = ErrorOr<schema::TypeGraph>;
    auto& diagnostics{ctx.diagnostics};
    auto files{load_files(project, target, ctx.sources, diagnostics)};
    RETURN_IF_ERROR(files);
    RETURN_IF_ERROR(scan(ctx.sources, ctx.tokens, *files, diagnostics));
    RETURN_IF_ERROR(parse(ctx.sources, ctx.tokens, ctx.forms, *files, diagnostics));
    Evaluator evaluator;
    EntryEvaluator evaluation{project, ctx.sources, ctx.tokens, ctx.forms, evaluator, diagnostics};
    auto selected{evaluation.evaluate(*files, target)};
    RETURN_IF_ERROR(selected);
    Manifest manifest{
        manifest_schema_version, TypeRegistry{ctx.registered_types}, ctx.declarations, {}};
    EntryAnalysis analysis{
        {diagnostics, ctx.sources, ctx.tokens, ctx.forms, evaluator, ctx.declarations}, manifest};
    RETURN_IF_ERROR(analysis.register_types(selected->registry));
    RETURN_IF_ERROR(analysis.analyze_declarations(*selected));
    return resolve_types(manifest, diagnostics);
}
}
