#include "test_utilities.h"

#include "schema_sources.h"
#include "test_context.h"

#include <lispb/cpp/cpp_ir.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/expr.h>
#include <lispb/cpp/indices.h>
#include <lispb/cpp/node_id.h>
#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/generated_file.h>
#include <lispb/generator.h>
#include <lispb/indices.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/manifest.h>
#include <lispb/schema/declarations/schema_version.h>
#include <lispb/schema/declarations/type_refs.h>
#include <lispb/schema/indices.h>
#include <lispb/schema/type_graph.h>
#include <lispb/strings.h>

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace lispb::cpp {

auto make_test_type_ref(TestContext& ctx, std::string_view name, LanguageKeyword form)
    -> TypeRefId {
    if (ctx.declarations.bindings.empty()) {
        parse_ok(ctx, "");
    }

    auto& types{ctx.declarations.type_refs};
    for (auto const& [id, binding] : ctx.declarations.bindings) {
        if (ctx.strings.view(binding.name) == name) {
            auto const type{types.append()};
            types.name[type] = binding.name;
            types.targets.emplace(type, id);
            types.form[type] = form;
            return type;
        }
    }
    throw std::runtime_error{"Missing test type"};
}

auto resolve_test_graph(TestContext& ctx, Manifest const& manifest) -> ErrorOr<TypeGraph> {
    using Result = ErrorOr<TypeGraph>;
    auto graph{resolve_type_graph(ctx.diagnostics, manifest)};
    RETURN_IF_ERROR(graph);
    auto output{lispb::detail::resolve_cpp_export(ctx.diagnostics, manifest, *graph, ctx.types)};
    RETURN_IF_ERROR(output);
    return graph;
}
auto export_ok(TestContext& ctx, Manifest const& manifest, TypeGraph const& graph) -> CppExport {
    return require_success(
        ctx.diagnostics,
        lispb::detail::resolve_cpp_export(ctx.diagnostics, manifest, graph, ctx.types));
}
auto lower_test_manifest(TestContext& ctx, Manifest manifest) -> ErrorOr<std::vector<ModuleId>> {
    using Result = ErrorOr<std::vector<ModuleId>>;

    auto graph_result{resolve_type_graph(ctx.diagnostics, manifest)};
    RETURN_IF_ERROR(graph_result);

    ModuleLowerer lowerer{ctx.diagnostics, ctx.ir, *graph_result};
    return lowerer.lower_modules(manifest);
}
auto parse_test_manifest(TestContext& ctx, std::string_view source) -> ErrorOr<Manifest> {
    static constexpr auto test_types = R"(
(external-type NativeInt)
(floating-point Real :format ieee754-binary32)
(floating-point Double :format ieee754-binary64)
(external-type Void)
(external-type Auto)
(external-type String)
(integer-scalar U64 :bit-width 64)
(integer-scalar U32 :bit-width 32)
(integer-scalar I32 :bit-width 32 :signed true)
(integer-scalar U8 :bit-width 8)
(integer-scalar I8 :bit-width 8 :signed true)
(integer-scalar U16 :bit-width 16)
(external-type Aligned256)
(external-type FTarget)
(external-type FFieldMask)
(external-type ValueRow)
(external-type NativeTarget)
(export-cpp
  (map NativeInt "int")
  (map Real "float")
  (map Double "double")
  (map Void "void")
  (map Auto "auto")
  (map String "std::string")
  (map U64 "std::uint64_t" :header "cstdint")
  (map U32 "std::uint32_t" :header "cstdint")
  (map I32 "std::int32_t" :header "cstdint")
  (map U8 "std::uint8_t" :header "cstdint")
  (map I8 "std::int8_t" :header "cstdint")
  (map U16 "std::uint16_t" :header "cstdint")
  (map Aligned256 "Aligned256")
  (map FTarget "FTarget")
  (map FFieldMask "FFieldMask")
  (map ValueRow "ValueRow")
  (map NativeTarget "Target"))
)";
    auto const file{ctx.sources.add("test.lispb", std::string{test_types} + std::string{source})};
    return analyze_module_source(ctx, file);
}
auto find_test_type(Strings const& strings, TypeGraph const& graph, std::string_view name)
    -> std::optional<TypeId> {
    auto const type_name{strings.find(name)};
    for (auto const node : graph.types()) {
        if (graph.name(node) == type_name) {
            return node;
        }
    }
    return std::nullopt;
}
auto render_test_manifest(TestContext& ctx, Manifest manifest)
    -> ErrorOr<std::vector<GeneratedFile>> {
    using Result = ErrorOr<std::vector<GeneratedFile>>;

    auto lower_test_manifest_result{lower_test_manifest(ctx, std::move(manifest))};
    RETURN_IF_ERROR(lower_test_manifest_result);

    ModuleRenderer renderer{ctx.diagnostics, ctx.ir};
    return renderer.render_modules(*lower_test_manifest_result);
}
auto parse_ok(TestContext& ctx, std::string_view source, std::source_location location)
    -> Manifest {
    return require_success(ctx.diagnostics, parse_test_manifest(ctx, source), location);
}
auto resolve_ok(TestContext& ctx, Manifest const& manifest, std::source_location location)
    -> TypeGraph {
    return require_success(
        ctx.diagnostics, resolve_type_graph(ctx.diagnostics, manifest), location);
}
auto lower_ok(TestContext& ctx, Manifest const& manifest, std::source_location location)
    -> std::vector<ModuleId> {
    return require_success(ctx.diagnostics, lower_test_manifest(ctx, manifest), location);
}
auto render_ok(TestContext& ctx, Manifest const& manifest, std::source_location location)
    -> std::vector<GeneratedFile> {
    return require_success(ctx.diagnostics, render_test_manifest(ctx, manifest), location);
}
auto render_ok(TestContext& ctx,
               Manifest manifest,
               TypeGraph const& graph,
               std::source_location location) -> std::vector<GeneratedFile> {
    ModuleLowerer lowerer{ctx.diagnostics, ctx.ir, graph};
    auto const modules{require_success(ctx.diagnostics, lowerer.lower_modules(manifest), location)};

    ModuleRenderer renderer{ctx.diagnostics, ctx.ir};
    return require_success(ctx.diagnostics, renderer.render_modules(modules), location);
}
auto collected_dependencies(CppIR const& ir, NodeId node) -> std::vector<TypeDependencyId> {
    std::vector<TypeDependencyId> result;
    ir.collect_dependencies(node, result);
    return result;
}
auto collected_dependencies(CppIR const& ir, Expr expression) -> std::vector<TypeDependencyId> {
    std::vector<TypeDependencyId> result;
    ir.collect_dependencies(expression, result);
    return result;
}
auto occurrences(std::string const& text, std::string const& value) -> std::size_t {
    std::size_t count{};
    auto position{text.find(value)};
    while (position != std::string::npos) {
        ++count;
        position = text.find(value, position + value.size());
    }
    return count;
}

}
