#pragma once
#include "../src/cpp_requests.h"
#include "../src/s7_export.h"

#include <lispb/error_or.h>
#include <lispb/syntax_indices.h>
#include <lispb/type_graph.h>

namespace lispb {
struct TestContext;

struct AnalyzedSchema {
    TypeGraph graph;
    cpp::Requests cpp;
    S7Exports exports;
};

auto analyze_module_source(TestContext& compiler, SourceFileId file) -> ErrorOr<AnalyzedSchema>;
} // namespace lispb
