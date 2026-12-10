#include <lispb/project.h>

#include <codegen/sexpr/handle_range.h>
#include <lispb/indices.h>
#include <lispb/project_module_id.h>
#include <lispb/rooted_path.h>
#include <lispb/strings.h>

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <optional>
#include <span>
#include <stdexcept>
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
auto Project::output_path(ProjectModuleId id) const -> RootedPath {
    return {modules_.output_bases()[id.value], strings_->view(modules_.output_paths()[id.value])};
}
auto Project::append(StringId name,
                     std::filesystem::path source,
                     StringId registry,
                     RootedPath const& output,
                     std::span<StringId const> imports) -> ProjectModuleId {
    ProjectModuleId id{static_cast<std::uint32_t>(modules_.num())};
    if (names_.contains(name)) {
        throw std::invalid_argument{std::format("duplicate module '{}'", strings_->view(name))};
    }
    if (std::ranges::contains(source_paths_, source)) {
        throw std::invalid_argument{std::format("duplicate module file '{}'", source.string())};
    }
    auto const range{codegen::sexpr::HandleRange{static_cast<std::uint32_t>(import_names_.size()),
                                                 static_cast<std::uint32_t>(imports.size())}};
    modules_.add(
        name, registry, range, output.base, strings_->intern(output.path.generic_string()));
    names_.emplace(name, id);
    import_names_.append_range(imports);
    source_paths_.push_back(std::move(source));
    return id;
}
void Project::resolve() {
    auto const modules{modules_.view().resolve()};
    auto const count{modules.num()};
    for (std::uint32_t i{}; i < count; ++i) {
        auto const range{modules.imports()[i]};
        for (auto name : std::span{import_names_}.subspan(range.offset, range.count)) {
            auto found{names_.find(name)};
            if (found == names_.end()) {
                throw std::invalid_argument{std::format("unknown module dependency: {} -> {}",
                                                        strings_->view(modules.names()[i]),
                                                        strings_->view(name))};
            }
            edges_.push_back(found->second);
        }
    }
    import_names_.clear();
    std::vector<ProjectModuleId> active;
    std::vector<ProjectModuleId> ordered;
    for (std::uint32_t index{}; index < count; ++index) {
        visit(ProjectModuleId{index}, active, ordered);
    }
}
void Project::visit(ProjectModuleId id,
                    std::vector<ProjectModuleId>& active,
                    std::vector<ProjectModuleId>& ordered) const {
    if (std::ranges::contains(ordered, id)) {
        return;
    }
    if (std::ranges::contains(active, id)) {
        std::string chain;
        for (auto member : active) {
            chain += std::string{module_name(member)} + " -> ";
        }
        throw std::invalid_argument{std::format("module cycle: {}{}", chain, module_name(id))};
    }
    active.push_back(id);
    for (auto dependency : imports(id)) {
        visit(dependency, active, ordered);
    }
    active.pop_back();
    ordered.push_back(id);
}
auto Project::closure(ProjectModuleId entry) const -> std::vector<ProjectModuleId> {
    std::vector<ProjectModuleId> active;
    std::vector<ProjectModuleId> ordered;
    visit(entry, active, ordered);
    return ordered;
}
}
