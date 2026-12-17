#pragma once
#include <lispb/error_or.h>
#include <lispb/project_module_id.h>
#include <lispb/schema/declarations/manifest.h>
#include <lispb/schema/declarations/module_handle.h>
#include <lispb/schema/type_graph.h>
#include <lispb/syntax/indices.h>

namespace lispb {
struct TestContext;
class Project;
auto resolve_test_project(TestContext& ctx, Project const& project, ProjectModuleId target)
    -> ErrorOr<schema::TypeGraph>;

auto analyze_module_source(TestContext& compiler, SourceFileId file) -> ErrorOr<Manifest>;
} // namespace lispb
