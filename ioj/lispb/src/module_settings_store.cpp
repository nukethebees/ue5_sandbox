#include <lispb/schema/declarations/module_settings_store.h>

#include <cassert>
#include <filesystem>

namespace lispb {

auto module_include_path(std::string_view const header) -> std::string {
    std::filesystem::path const file{header};
    auto const path{file.generic_string()};
    constexpr std::string_view prefix{"include/"};
    if (path.starts_with(prefix)) {
        return path.substr(prefix.size());
    }
    if (auto const root{path.rfind("/include/")}; root != std::string::npos) {
        return path.substr(root + 1 + prefix.size());
    }
    return file.filename().generic_string();
}

auto ModuleSettingsStore::index(ModuleSettingsId id) const -> std::uint32_t {
    auto const row{Indexing::offset(id)};
    assert(row < name.size());
    return row;
}
auto ModuleSettingsStore::append() -> ModuleSettingsId {
    auto const index{static_cast<std::uint32_t>(name.size())};
    name.push_back({});
    header.push_back({});
    source.push_back({});
    namespace_name.push_back({});
    prelude_lines.push_back({});
    epilogue_lines.push_back({});
    return ModuleSettingsId{index + 1};
}
void ModuleSettingsStore::clear() {
    name.clear();
    header.clear();
    source.clear();
    namespace_name.clear();
    prelude_lines.clear();
    epilogue_lines.clear();
}

}
