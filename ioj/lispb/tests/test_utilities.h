#pragma once

#include "../src/validation.h"
#include "schema_sources.h"
#include "test_context.h"

#include <lispb/cpp/cpp_ir.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/expr.h>
#include <lispb/cpp/indices.h>
#include <lispb/cpp/node_id.h>
#include <lispb/error_or.h>
#include <lispb/generated_file.h>
#include <lispb/generator.h>
#include <lispb/indices.h>
#include <lispb/schema/indices.h>
#include <lispb/schema/type_graph.h>
#include <lispb/strings.h>

#include <cstddef>
#include <optional>
#include <source_location>
#include <string>
#include <string_view>
#include <vector>

namespace lispb::cpp {

template <typename Id>
inline auto test_text(Strings const& strings, Id const id) -> std::string_view {
    return strings.view(id);
}

template <typename Id>
inline auto test_text(Strings const& strings, std::optional<Id> const id)
    -> std::optional<std::string_view> {
    return id ? std::optional{strings.view(*id)} : std::nullopt;
}

auto analyze_source(TestContext& ctx, std::string_view source) -> ErrorOr<AnalyzedSchema>;
auto check_export(TestContext& ctx, AnalyzedSchema const& analyzed) -> ErrorOr<CppExport>;
auto export_ok(TestContext& ctx, AnalyzedSchema const& analyzed) -> CppExport;
auto lower_graph(TestContext& ctx, AnalyzedSchema const& analyzed)
    -> ErrorOr<std::vector<ModuleId>>;
auto find_test_type(Strings const& strings, TypeGraph const& graph, std::string_view name)
    -> std::optional<TypeId>;

auto render_graph(TestContext& ctx, AnalyzedSchema const& analyzed)
    -> ErrorOr<std::vector<GeneratedFile>>;

auto analyze_ok(TestContext& ctx,
                std::string_view source,
                std::source_location location = std::source_location::current()) -> AnalyzedSchema;
auto lower_ok(TestContext& ctx,
              AnalyzedSchema const& analyzed,
              std::source_location location = std::source_location::current())
    -> std::vector<ModuleId>;
auto render_ok(TestContext& ctx,
               AnalyzedSchema const& analyzed,
               std::source_location location = std::source_location::current())
    -> std::vector<GeneratedFile>;
auto collected_dependencies(CppIR const& ir, NodeId node) -> std::vector<TypeDependencyId>;

auto collected_dependencies(CppIR const& ir, Expr expression) -> std::vector<TypeDependencyId>;

auto occurrences(std::string const& text, std::string const& value) -> std::size_t;

}
