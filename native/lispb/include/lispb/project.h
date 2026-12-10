#pragma once

#include <codegen/sexpr/handle_range.h>
#include <codegen/sexpr/source_span.h>
#include <lispb/indices.h>
#include <lispb/project_module_id.h>
#include <lispb/rooted_path.h>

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

    struct Documentation {
        ProjectModuleId target;
        std::filesystem::path path;
        std::vector<StringId> roots;
    };
    struct MaterialOutput {
        ProjectModuleId target;
        StringId name;
        std::filesystem::path path;
    };
    std::vector<std::filesystem::path> dependencies;
    std::vector<MaterialOutput> material_outputs;
    std::vector<Documentation> documentation;
    std::filesystem::path root;
    std::filesystem::path unreal_project_root;
    [[nodiscard]] auto strings() const -> Strings& { return *strings_; }
    [[nodiscard]] auto find_module(std::string_view name) const -> std::optional<ProjectModuleId>;
    struct Module {
        StringId name;
        std::filesystem::path source;
        codegen::sexpr::SourceSpan span;
        codegen::sexpr::HandleRange imports;
        StringId registry;
        RootedPath output;
    };
    auto module_count() const -> std::size_t { return modules_.size(); }
    auto module(ProjectModuleId id) const -> Module const& { return modules_[id.value]; }
    auto module_name(ProjectModuleId id) const -> std::string_view;
    auto output_path(ProjectModuleId id) const -> RootedPath { return module(id).output; }
    auto imports(ProjectModuleId id) const -> std::span<ProjectModuleId const>;
    auto closure(ProjectModuleId entry) const -> std::vector<ProjectModuleId>;
    auto append(Module module, std::span<StringId const> imports) -> ProjectModuleId;
    void resolve();
  private:
    void visit(ProjectModuleId id,
               std::vector<ProjectModuleId>& active,
               std::vector<ProjectModuleId>& ordered) const;
    Strings* strings_;
    std::vector<Module> modules_;
    std::vector<StringId> import_names_;
    std::vector<ProjectModuleId> edges_;
    std::unordered_map<StringId, ProjectModuleId> names_;
};
}
