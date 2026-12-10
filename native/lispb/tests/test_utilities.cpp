#include "test_utilities.h"

#include "compiler_test_context.h"

#include <lispb/compiler_storage.h>
#include <lispb/cpp/cpp_ir.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/expr.h>
#include <lispb/cpp/indices.h>
#include <lispb/cpp/node_id.h>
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
#include <lispb/source_loader.h>
#include <lispb/strings.h>

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace lispb::cpp {

auto make_test_type_ref(CompilerTestContext& ctx, std::string_view spelling) -> TypeRefId {
    auto& types{ctx.storage.declarations.type_refs};
    auto const type{types.append()};
    types.name[types.index(type)] = ctx.storage.strings.intern(spelling);
    if (auto logical{recognize_reference(ctx.storage.strings, types.name[type])}) {
        types.logical_names.emplace(type, *logical);
    }
    return type;
}
auto make_test_registry(CompilerTestContext& ctx, std::vector<TestTypeRegistration> const& entries)
    -> TypeRegistry {
    TypeRegistry types{ctx.storage.registered_types};
    for (auto const& [name, type] : entries) {
        types.add(name, type);
    }
    return types;
}
auto lower_test_manifest(CompilerTestContext& ctx, Manifest manifest) -> std::vector<ModuleId> {
    auto const graph{schema::resolve_type_graph(manifest)};
    return lower_modules(ctx.ir, manifest, graph);
}
auto parse_test_manifest(CompilerTestContext& ctx,
                         std::string_view source,
                         std::vector<TestTypeRegistration> const& registrations) -> Manifest {
    auto& storage{ctx.storage};
    auto const file{storage.sources.add("test.lispb", source)};
    return {manifest_schema_version,
            make_test_registry(ctx, registrations),
            storage.declarations,
            parse_module_source(storage, file)};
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
auto render_test_manifest(CompilerTestContext& ctx, Manifest manifest)
    -> std::vector<GeneratedFile> {
    return render_modules(ctx.ir, lower_test_manifest(ctx, std::move(manifest)));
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
