#pragma once
#include <lispb/error_or.h>
#include <lispb/project_module_id.h>
#include <lispb/schema/declarations/manifest.h>
#include <lispb/schema/declarations/module_handle.h>
#include <lispb/schema/declarations/type_registry.h>
#include <lispb/schema/type_graph.h>
#include <lispb/syntax/indices.h>

#include <filesystem>
#include <span>
#include <vector>

namespace lispb {
struct TestContext;
class Project;
auto resolve_test_project(TestContext& ctx, Project const& project, ProjectModuleId target)
    -> ErrorOr<schema::TypeGraph>;

struct LoadedTypeRegistry {
    TypeRegistry types;
    std::vector<SourceFileId> sources;
};

auto load_type_registry(TestContext& compiler, std::filesystem::path const& root)
    -> ErrorOr<LoadedTypeRegistry>;
auto analyze_module_source(TestContext& compiler, lispb::SourceFileId file)
    -> ErrorOr<std::vector<ModuleHandle>>;

auto load_sources(TestContext& compiler,
                  LoadedTypeRegistry const& registry,
                  std::span<std::filesystem::path const> module_paths) -> ErrorOr<Manifest>;

auto load_sources(TestContext& compiler,
                  std::filesystem::path const& types_path,
                  std::span<std::filesystem::path const> module_paths) -> ErrorOr<Manifest>;

} // namespace lispb
