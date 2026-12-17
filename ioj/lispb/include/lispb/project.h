#pragma once
#include <lispb/error_or.h>
#include <lispb/indices.h>
#include <lispb/project_module_id.h>
#include <lispb/project_tables.h>
#include <lispb/syntax/handle_range.h>
#include <lispb/syntax/source_span.h>

#include <cassert>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>
namespace lispb {
class Strings;

class Project {
  public:
    explicit Project(Strings& strings)
        : strings_{&strings} {}
    Project(Project const&) = delete;
    auto operator=(Project const&) -> Project& = delete;
    Project(Project&&) noexcept = default;
    auto operator=(Project&&) noexcept -> Project& = default;

    DocumentationOutputs documentation;
    std::vector<StringId> documentation_roots;
    std::filesystem::path root;
    [[nodiscard]] auto strings() const -> Strings& { return *strings_; }
    [[nodiscard]] auto find_module(std::string_view name) const -> std::optional<ProjectModuleId>;
    auto module_count() const -> std::size_t { return modules_.num(); }
    auto source(ProjectModuleId id) const -> std::filesystem::path const& {
        return source_paths_[id.value];
    }
    auto registry(ProjectModuleId id) const -> std::optional<ProjectModuleId> {
        return registries_[id.value];
    }
    auto module_name(ProjectModuleId id) const -> std::string_view;
    auto output_path(ProjectModuleId id) const -> std::filesystem::path;
    auto imports(ProjectModuleId id) const -> std::span<ProjectModuleId const>;
    auto closure(ProjectModuleId entry) const -> std::span<ProjectModuleId const> {
        return closures_[entry.value];
    }
    auto append(Diagnostics& diagnostics,
                SourceSpan location,
                StringId name,
                std::filesystem::path source,
                StringId registry,
                std::filesystem::path const& output,
                std::span<StringId const> imports) -> ErrorOr<ProjectModuleId>;
    auto resolve(Diagnostics& diagnostics, SourceSpan location) -> DiagnosticId;
  private:
    auto visit(Diagnostics& diagnostics,
               SourceSpan location,
               ProjectModuleId id,
               std::vector<ProjectModuleId>& active) -> DiagnosticId;
    Strings* strings_;
    ProjectModules modules_;
    std::vector<std::filesystem::path> source_paths_;
    std::vector<StringId> import_names_;
    std::vector<ProjectModuleId> edges_;
    std::vector<std::vector<ProjectModuleId>> closures_;
    std::vector<std::optional<ProjectModuleId>> registries_;
    std::unordered_map<StringId, ProjectModuleId> names_;
};
}
