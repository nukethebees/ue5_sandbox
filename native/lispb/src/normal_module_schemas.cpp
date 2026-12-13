#include <lispb/schema/declarations/normal_module_schemas.h>

#include "schema_columns.h"

#include <cassert>

namespace lispb {

auto NormalModuleSchemas::index(ModuleHandle id) const -> std::uint32_t {
    auto const row{Indexing::offset(id)};
    assert(row < settings.size());
    return row;
}
auto NormalModuleSchemas::append() -> ModuleHandle {
    auto const index{static_cast<std::uint32_t>(settings.size())};
    assert(index < 0x00fffffe);
    links.emplace_back();
    settings.push_back({});
    declarations.push_back({});
    s7_constructors.push_back(false);
    return ModuleHandle{(static_cast<std::uint32_t>(ModuleKind::normal) << 24) | (index + 1)};
}
void NormalModuleSchemas::clear() {
    detail::clear_schema_columns(links, settings, declarations, s7_constructors);
}

}
