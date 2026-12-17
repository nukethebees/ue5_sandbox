#include "test_utilities.h"

#include "schema_sources.h"
#include "test_context.h"
#include <ioj/expected.h>

#include <lispb/cpp/cpp_ir.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/expr.h>
#include <lispb/cpp/indices.h>
#include <lispb/cpp/node_id.h>
#include <lispb/diagnostics.h>
#include <lispb/generated_file.h>
#include <lispb/generator.h>
#include <lispb/indices.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/manifest.h>
#include <lispb/schema/declarations/schema_version.h>
#include <lispb/schema/declarations/type_refs.h>
#include <lispb/schema/declarations/type_registry.h>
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

auto make_test_type_ref(TestContext& ctx, std::string_view spelling) -> TypeRefId {
    auto& types{ctx.declarations.type_refs};
    auto const type{types.append()};
    types.name[types.index(type)] = ctx.strings.intern(spelling);
    if (auto logical{recognize_reference(ctx.strings, types.name[type])}) {
        types.logical_names.emplace(type, *logical);
    }
    return type;
}
auto make_test_registry(TestContext& ctx, std::vector<TestTypeRegistration> const& entries)
    -> TypeRegistry {
    TypeRegistry types{ctx.registered_types};
    for (auto const& [name, type] : entries) {
        types.add(name, type);
    }
    return types;
}
auto lower_test_manifest(TestContext& ctx, Manifest manifest) -> ErrorOr<std::vector<ModuleId>> {
    using Result = ErrorOr<std::vector<ModuleId>>;

    auto graph_result{schema::resolve_type_graph(ctx.diagnostics, manifest)};
    if (!graph_result) {
        return ioj::err<Result>(graph_result.error());
    }
    auto const graph{(*graph_result)};
    return lower_modules(ctx.diagnostics, ctx.ir, manifest, graph);
}
auto parse_test_manifest(TestContext& ctx,
                         std::string_view source,
                         std::vector<TestTypeRegistration> const& registrations)
    -> ErrorOr<Manifest> {
    using Result = ErrorOr<Manifest>;

    auto const file{ctx.sources.add("test.lispb", source)};
    auto analyze_module_source_result{analyze_module_source(ctx, file)};
    if (!analyze_module_source_result) {
        return ioj::err<Result>(analyze_module_source_result.error());
    }
    return ioj::ok<Result>(Manifest{manifest_schema_version,
                                    make_test_registry(ctx, registrations),
                                    ctx.declarations,
                                    (*std::move(analyze_module_source_result))});
}
auto find_test_type(schema::TypeGraph const& graph, std::string_view module, std::string_view name)
    -> std::optional<schema::TypeId> {
    auto const module_name{graph.strings().find(module)};
    auto const type_name{graph.strings().find(name)};
    for (auto const node : graph.types()) {
        if (graph.module_name(node) == module_name && graph.name(node) == type_name) {
            return node;
        }
    }
    return std::nullopt;
}
auto render_test_manifest(TestContext& ctx, Manifest manifest)
    -> ErrorOr<std::vector<GeneratedFile>> {
    using Result = ErrorOr<std::vector<GeneratedFile>>;

    auto lower_test_manifest_result{lower_test_manifest(ctx, std::move(manifest))};
    if (!lower_test_manifest_result) {
        return ioj::err<Result>(lower_test_manifest_result.error());
    }
    return render_modules(ctx.diagnostics, ctx.ir, (*std::move(lower_test_manifest_result)));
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
