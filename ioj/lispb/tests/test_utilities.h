#pragma once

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
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/manifest.h>
#include <lispb/schema/declarations/schema_range.h>
#include <lispb/schema/declarations/schema_version.h>
#include <lispb/schema/declarations/type_registry.h>
#include <lispb/schema/indices.h>
#include <lispb/schema/type_graph.h>
#include <lispb/strings.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <optional>
#include <source_location>
#include <string>
#include <string_view>
#include <vector>

namespace lispb::cpp {

inline void
    expect_dependency_edge(schema::TypeGraph const& graph,
                           schema::TypeId const consumer,
                           schema::TypeId const dependency,
                           std::source_location const location = std::source_location::current()) {
    ::testing::ScopedTrace const trace{
        location.file_name(), static_cast<int>(location.line()), "dependency edge"};
    EXPECT_TRUE(std::ranges::contains(graph.dependencies_of(consumer), dependency));
}

template <typename Store, typename Initialise>
auto append_test_row(Store& store, Initialise initialise) {
    auto const id{store.append()};
    initialise(id);
    return id;
}

template <typename Id>
inline auto test_text(Strings const& strings, Id const id) -> std::string_view {
    return strings.view(id);
}

template <typename Id>
inline auto test_text(Strings const& strings, std::optional<Id> const id)
    -> std::optional<std::string_view> {
    return id ? std::optional{strings.view(*id)} : std::nullopt;
}

template <typename Id>
inline auto test_items(Declarations const& declarations, SchemaRange<Id> const range) {
    auto const items{declarations.items(range)};
    if constexpr (std::same_as<Id, StringId>) {
        std::vector<std::string> result;
        for (auto const item : items) {
            result.emplace_back(declarations.strings().view(item));
        }
        return result;
    } else {
        return std::vector<Id>{items.begin(), items.end()};
    }
}

auto make_test_type_ref(TestContext& ctx, std::string_view spelling) -> TypeRefId;

struct TestTypeRegistration {
    std::string_view name;
    CppTypeId type;
};

auto make_test_registry(TestContext& ctx, std::vector<TestTypeRegistration> const& entries = {})
    -> TypeRegistry;

auto lower_test_manifest(TestContext& ctx, Manifest manifest) -> ErrorOr<std::vector<ModuleId>>;

auto parse_test_manifest(TestContext& ctx,
                         std::string_view source,
                         std::vector<TestTypeRegistration> const& registrations = {})
    -> ErrorOr<Manifest>;

auto find_test_type(schema::TypeGraph const& graph, std::string_view module, std::string_view name)
    -> std::optional<schema::TypeId>;

auto render_test_manifest(TestContext& ctx, Manifest manifest)
    -> ErrorOr<std::vector<GeneratedFile>>;

auto parse_ok(TestContext& ctx,
              std::string_view source,
              std::vector<TestTypeRegistration> const& registrations = {},
              std::source_location location = std::source_location::current()) -> Manifest;
auto resolve_ok(TestContext& ctx,
                Manifest const& manifest,
                std::source_location location = std::source_location::current())
    -> schema::TypeGraph;
auto lower_ok(TestContext& ctx,
              Manifest const& manifest,
              std::source_location location = std::source_location::current())
    -> std::vector<ModuleId>;
auto render_ok(TestContext& ctx,
               Manifest const& manifest,
               std::source_location location = std::source_location::current())
    -> std::vector<GeneratedFile>;
auto render_ok(TestContext& ctx,
               Manifest const& manifest,
               schema::TypeGraph const& graph,
               std::source_location location = std::source_location::current())
    -> std::vector<GeneratedFile>;

auto collected_dependencies(CppIR const& ir, NodeId node) -> std::vector<TypeDependencyId>;

auto collected_dependencies(CppIR const& ir, Expr expression) -> std::vector<TypeDependencyId>;

auto occurrences(std::string const& text, std::string const& value) -> std::size_t;

}
