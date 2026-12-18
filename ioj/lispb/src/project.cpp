#include <lispb/project.h>

#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/handle_range.h>
#include <lispb/indices.h>
#include <lispb/project_module_id.h>
#include <lispb/strings.h>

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
    return find_module(strings_->find(name));
}

auto Project::find_module(StringId name) const -> std::optional<ProjectModuleId> {
    auto const names{modules_.names()};
    auto const found{std::ranges::find(names, name)};
    if (found == names.end()) {
        return {};
    }

    return ProjectModuleId{static_cast<std::uint32_t>(found - names.begin())};
}

auto Project::module_name(ProjectModuleId id) const -> std::string_view {
    return strings_->view(modules_.names()[id.value]);
}

auto Project::imports(ProjectModuleId id) const -> std::span<ProjectModuleId const> {
    auto range{modules_.imports()[id.value]};
    return std::span{edges_}.subspan(range.offset, range.count);
}

auto Project::closure(ProjectModuleId entry) const -> std::vector<ProjectModuleId> {
    std::vector<bool> visited(module_count());
    std::vector<ProjectModuleId> ordered;

    auto visit = [&](auto&& self, ProjectModuleId id) -> void {
        if (visited[id.value]) {
            return;
        }

        visited[id.value] = true;
        for (auto dependency : imports(id)) {
            self(self, dependency);
        }

        ordered.push_back(id);
    };

    visit(visit, entry);
    return ordered;
}

auto Project::output_path(ProjectModuleId id) const -> std::filesystem::path {
    return (root / strings_->view(modules_.output_paths()[id.value])).lexically_normal();
}

auto Project::append(Diagnostics& diagnostics,
                     SourceSpan location,
                     StringId name,
                     std::filesystem::path source,
                     std::filesystem::path const& output,
                     std::span<StringId const> imports) -> ErrorOr<ProjectModuleId> {
    using Result = ErrorOr<ProjectModuleId>;

    ProjectModuleId id{static_cast<std::uint32_t>(modules_.num())};
    if (find_module(name)) {
        return err<Result>(
            diagnostics.add<DiagnosticKind::duplicate_module>(location, strings_->view(name)));
    }

    if (std::ranges::contains(source_paths_, source)) {
        return err<Result>(
            diagnostics.add<DiagnosticKind::duplicate_module_file>(location, source.string()));
    }

    auto const offset{static_cast<std::uint32_t>(import_names_.size())};
    import_names_.append_range(imports);
    modules_.add(name,
                 HandleRange{offset, static_cast<std::uint32_t>(imports.size())},
                 strings_->intern(output.generic_string()));
    source_paths_.push_back(std::move(source));

    return ok<Result>(id);
}

auto Project::resolve(Diagnostics& diagnostics, SourceSpan location) -> DiagnosticId {
    using Result = DiagnosticId;

    auto const modules{modules_.view().resolve()};
    auto const count{modules.num()};

    for (std::uint32_t i{}; i < count; ++i) {
        auto const range{modules.imports()[i]};

        for (auto name : std::span{import_names_}.subspan(range.offset, range.count)) {
            auto const found{find_module(name)};
            if (!found) {
                return diagnostics.add<DiagnosticKind::unknown_module_dependency>(
                    location, strings_->view(modules.names()[i]), strings_->view(name));
            }

            edges_.push_back(*found);
        }
    }

    std::vector<StringId>{}.swap(import_names_);

    std::vector<std::uint8_t> states(count);
    std::vector<ProjectModuleId> active;

    auto visit = [&](auto&& self, ProjectModuleId id) -> DiagnosticId {
        auto& state{states[id.value]};
        if (state == 2) {
            return {};
        }

        if (state == 1) {
            std::string chain;
            for (auto member : active) {
                chain += std::string{module_name(member)} + " -> ";
            }

            return diagnostics.add<DiagnosticKind::module_cycle>(location, chain, module_name(id));
        }

        state = 1;
        active.push_back(id);

        for (auto dependency : imports(id)) {
            RETURN_IF_ERROR(self(self, dependency));
        }

        active.pop_back();
        state = 2;
        return {};
    };

    for (std::uint32_t index{}; index < count; ++index) {
        RETURN_IF_ERROR(visit(visit, ProjectModuleId{index}));
    }

    return {};
}
}
