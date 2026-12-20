#pragma once

#include "../src/validation.h"
#include "schema_sources.h"
#include "test_context.h"

#include <lispb/cpp/cpp_file_definition.h>
#include <lispb/error_or.h>
#include <lispb/generator.h>
#include <lispb/semantic_indices.h>
#include <lispb/strings.h>
#include <lispb/text_artifact.h>
#include <lispb/type_graph.h>

#include <optional>
#include <source_location>
#include <string_view>
#include <vector>

namespace lispb::cpp {

auto analyze_source(TestContext& ctx, std::string_view source) -> ErrorOr<AnalyzedSchema>;
auto check_export(TestContext& ctx, AnalyzedSchema const& analyzed) -> ErrorOr<CppExport>;
auto lower_graph(TestContext& ctx, AnalyzedSchema const& analyzed)
    -> ErrorOr<std::vector<CppFileDefinition>>;
auto find_test_type(Strings const& strings, TypeGraph const& graph, std::string_view name)
    -> std::optional<TypeId>;

auto render_graph(TestContext& ctx, AnalyzedSchema const& analyzed)
    -> ErrorOr<std::vector<TextArtifact>>;

auto analyze_ok(TestContext& ctx,
                std::string_view source,
                std::source_location location = std::source_location::current()) -> AnalyzedSchema;
auto render_ok(TestContext& ctx,
               AnalyzedSchema const& analyzed,
               std::source_location location = std::source_location::current())
    -> std::vector<TextArtifact>;

}
