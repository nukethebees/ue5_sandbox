#pragma once
#include "../src/cpp_requests.h"

#include <lispb/error_or.h>
#include <lispb/semantic_model.h>
#include <lispb/syntax_indices.h>
#include <lispb/type_graph.h>

namespace lispb {
struct TestContext;

struct AnalyzedSchema {
    TypeGraph graph;
    SemanticModel semantic;
    cpp::Requests cpp;
};

auto analyze_module_source(TestContext& compiler, SourceFileId file) -> ErrorOr<AnalyzedSchema>;
} // namespace lispb
