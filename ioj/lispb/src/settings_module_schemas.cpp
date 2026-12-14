#include <lispb/schema/declarations/settings_module_schemas.h>

#include "schema_columns.h"

#include <lispb/language_keyword.h>

#include <cassert>

namespace lispb {

auto SettingsModuleSchemas::index(ModuleHandle id) const -> std::uint32_t {
    auto const row{Indexing::offset(id)};
    assert(row < settings.size());
    return row;
}
auto SettingsModuleSchemas::append() -> ModuleHandle {
    auto const index{static_cast<std::uint32_t>(settings.size())};
    assert(index < 0x00fffffe);
    settings.push_back({});
    state_name.push_back({});
    storage_module.push_back({});
    export_specifier.push_back({});
    categories.push_back({});
    settings_list.push_back({});
    return ModuleHandle{(static_cast<std::uint32_t>(LanguageKeyword::settings_module) << 24) |
                        (index + 1)};
}
void SettingsModuleSchemas::clear() {
    detail::clear_schema_columns(
        settings, state_name, storage_module, export_specifier, categories, settings_list);
}

}
