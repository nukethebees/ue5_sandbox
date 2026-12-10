#include <lispb/schema/declarations/module_settings_store.h>

#include <cassert>

namespace lispb::codegen {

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
    header_include.push_back({});
    namespace_name.push_back({});
    prelude_lines.push_back({});
    epilogue_lines.push_back({});
    return ModuleSettingsId{index + 1};
}
void ModuleSettingsStore::clear() {
    name.clear();
    header.clear();
    source.clear();
    header_include.clear();
    namespace_name.clear();
    prelude_lines.clear();
    epilogue_lines.clear();
}

}
