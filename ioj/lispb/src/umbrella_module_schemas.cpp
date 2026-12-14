#include <lispb/schema/declarations/umbrella_module_schemas.h>

#include "schema_columns.h"

#include <lispb/language_keyword.h>

#include <cassert>

namespace lispb {

auto UmbrellaModuleSchemas::index(ModuleHandle id) const -> std::uint32_t {
    auto const row{Indexing::offset(id)};
    assert(row < settings.size());
    return row;
}
auto UmbrellaModuleSchemas::append() -> ModuleHandle {
    auto const index{static_cast<std::uint32_t>(settings.size())};
    assert(index < 0x00fffffe);
    settings.push_back({});
    headers.push_back({});
    return ModuleHandle{(static_cast<std::uint32_t>(LanguageKeyword::umbrella_module) << 24) |
                        (index + 1)};
}
void UmbrellaModuleSchemas::clear() {
    detail::clear_schema_columns(settings, headers);
}

}
