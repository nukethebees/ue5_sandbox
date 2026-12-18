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
#include <lispb/schema_indices.h>
#include <lispb/semantic_model.h>
#include <lispb/strings.h>
#include <lispb/type_graph.h>

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace lispb::cpp {

auto check_export(TestContext& ctx, AnalyzedSchema const& analyzed) -> ErrorOr<CppExport> {
    return lispb::detail::resolve_cpp_export(
        ctx.diagnostics, analyzed.graph, analyzed.semantic, analyzed.cpp, ctx.types);
}

auto export_ok(TestContext& ctx, AnalyzedSchema const& analyzed) -> CppExport {
    return require_success(ctx.diagnostics, check_export(ctx, analyzed));
}

auto lower_graph(TestContext& ctx, AnalyzedSchema const& analyzed)
    -> ErrorOr<std::vector<ModuleId>> {
    using Result = ErrorOr<std::vector<ModuleId>>;
    auto output{check_export(ctx, analyzed)};
    RETURN_IF_ERROR(output);
    ModuleLowerer lowerer{ctx.diagnostics, ctx.ir, analyzed.graph, analyzed.semantic};
    return lowerer.lower_modules(std::move(*output));
}

auto analyze_source(TestContext& ctx, std::string_view source) -> ErrorOr<AnalyzedSchema> {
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
auto render_graph(TestContext& ctx, AnalyzedSchema const& analyzed)
    -> ErrorOr<std::vector<GeneratedFile>> {
    using Result = ErrorOr<std::vector<GeneratedFile>>;

    auto modules{lower_graph(ctx, analyzed)};
    RETURN_IF_ERROR(modules);

    ModuleRenderer renderer{ctx.diagnostics, ctx.ir};
    return renderer.render_modules(*modules);
}
auto analyze_ok(TestContext& ctx, std::string_view source, std::source_location location)
    -> AnalyzedSchema {
    return require_success(ctx.diagnostics, analyze_source(ctx, source), location);
}
auto lower_ok(TestContext& ctx, AnalyzedSchema const& analyzed, std::source_location location)
    -> std::vector<ModuleId> {
    return require_success(ctx.diagnostics, lower_graph(ctx, analyzed), location);
}
auto render_ok(TestContext& ctx, AnalyzedSchema const& analyzed, std::source_location location)
    -> std::vector<GeneratedFile> {
    return require_success(ctx.diagnostics, render_graph(ctx, analyzed), location);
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
