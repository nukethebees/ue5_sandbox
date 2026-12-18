#pragma once
#include "../src/schema_analysis.h"

#include <lispb/error_or.h>
#include <lispb/syntax/indices.h>

namespace lispb {
struct TestContext;

auto analyze_module_source(TestContext& compiler, SourceFileId file) -> ErrorOr<AnalyzedSchema>;
} // namespace lispb
