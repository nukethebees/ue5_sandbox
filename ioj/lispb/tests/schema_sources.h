#pragma once
#include <lispb/error_or.h>
#include <lispb/schema/declarations/manifest.h>
#include <lispb/syntax/indices.h>

namespace lispb {
struct TestContext;

auto analyze_module_source(TestContext& compiler, SourceFileId file) -> ErrorOr<Manifest>;
} // namespace lispb
