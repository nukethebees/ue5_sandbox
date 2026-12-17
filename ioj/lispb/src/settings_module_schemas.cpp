#include <lispb/schema/declarations/settings_module_schemas.h>

#include "schema_columns.h"

#include <lispb/language_keyword.h>

#include <cassert>

namespace lispb {

auto SettingsModuleSchemas::append() -> ModuleHandle {
    auto const index{static_cast<std::uint32_t>(settings.size())};
    assert(index < 0x00fffffe);

    lispb::detail::append_defaults(
        settings, span, state_name, storage_module, export_specifier, categories, settings_list);
    return ModuleHandle{(static_cast<std::uint32_t>(LanguageKeyword::settings_module) << 24) |
                        (index + 1)};
}

}
