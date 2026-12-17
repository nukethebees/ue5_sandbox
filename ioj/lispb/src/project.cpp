#include <lispb/project.h>

#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/indices.h>
#include <lispb/project_module_id.h>
#include <lispb/strings.h>
#include <lispb/syntax/handle_range.h>

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace lispb {

auto Project::find_module(std::string_view name) const -> std::optional<ProjectModuleId> {
    auto found{names_.find(strings_->find(name))};
    if (found == names_.end()) {
        return {};
    }
    return found->second;
}
auto Project::module_name(ProjectModuleId id) const -> std::string_view {
    return strings_->view(modules_.names()[id.value]);
}
auto Project::imports(ProjectModuleId id) const -> std::span<ProjectModuleId const> {
    auto range{modules_.imports()[id.value]};
    return std::span{edges_}.subspan(range.offset, range.count);
}
auto Project::output_path(ProjectModuleId id) const -> std::filesystem::path {
    return (root / strings_->view(modules_.output_paths()[id.value])).lexically_normal();
}
auto Project::append(Diagnostics& diagnostics,
                     SourceSpan location,
                     StringId name,
                     std::filesystem::path source,
                     StringId registry,
                     std::filesystem::path const& output,
                     std::span<StringId const> imports) -> ErrorOr<ProjectModuleId> {
    using Result = ErrorOr<ProjectModuleId>;

    ProjectModuleId id{static_cast<std::uint32_t>(modules_.num())};
    if (names_.contains(name)) {
        return err<Result>(
            diagnostics.add<DiagnosticKind::duplicate_module>(location, strings_->view(name)));
    }
    if (std::ranges::contains(source_paths_, source)) {
        return err<Result>(
            diagnostics.add<DiagnosticKind::duplicate_module_file>(location, source.string()));
    }
    auto const offset{import_names_.size()};
    import_names_.append_range(imports);
    auto const registry_present{registry != StringId{}};
    if (registry_present) {
        import_names_.push_back(registry);
    }
    auto const range{
        lispb::HandleRange{static_cast<std::uint32_t>(offset),
                           static_cast<std::uint32_t>(imports.size() + registry_present)}};
    modules_.add(name, registry, range, strings_->intern(output.generic_string()));
    names_.emplace(name, id);
    source_paths_.push_back(std::move(source));
    return ok<Result>(id);
}
auto Project::resolve(Diagnostics& diagnostics, SourceSpan location) -> DiagnosticId {
    using Result = DiagnosticId;

    auto const modules{modules_.view().resolve()};
    auto const count{modules.num()};
    registries_.resize(count);
    closures_.resize(count);
    for (std::uint32_t i{}; i < count; ++i) {
        auto const range{modules.imports()[i]};
        for (auto name : std::span{import_names_}.subspan(range.offset, range.count)) {
            auto found{names_.find(name)};
            if (found == names_.end()) {
                return diagnostics.add<DiagnosticKind::unknown_module_dependency>(
                    location, strings_->view(modules.names()[i]), strings_->view(name));
            }
            edges_.push_back(found->second);
            if (name == modules.registries()[i]) {
                registries_[i] = found->second;
            }
        }
    }
    std::vector<StringId>{}.swap(import_names_);
    std::vector<ProjectModuleId> active;
    for (std::uint32_t index{}; index < count; ++index) {
        RETURN_IF_ERROR(visit(diagnostics, location, ProjectModuleId{index}, active));
    }
    return {};
}
auto Project::visit(Diagnostics& diagnostics,
                    SourceSpan location,
                    ProjectModuleId id,
                    std::vector<ProjectModuleId>& active) -> DiagnosticId {
    using Result = DiagnosticId;

    auto& ordered{closures_[id.value]};
    if (!ordered.empty() && ordered.back() == id) {
        return {};
    }
    if (std::ranges::contains(active, id)) {
        std::string chain;
        for (auto member : active) {
            chain += std::string{module_name(member)} + " -> ";
        }
        return diagnostics.add<DiagnosticKind::module_cycle>(location, chain, module_name(id));
    }
    active.push_back(id);
    std::vector<bool> included(module_count());
    for (auto dependency : imports(id)) {
        RETURN_IF_ERROR(visit(diagnostics, location, dependency, active));
        for (auto member : closure(dependency)) {
            if (!included[member.value]) {
                included[member.value] = true;
                ordered.push_back(member);
            }
        }
    }
    active.pop_back();
    ordered.push_back(id);
    return {};
}
}
