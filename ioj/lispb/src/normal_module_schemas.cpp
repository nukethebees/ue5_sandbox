#include <lispb/schema/declarations/normal_module_schemas.h>

#include "schema_columns.h"

#include <lispb/language_keyword.h>

#include <cassert>

namespace lispb {

auto NormalModuleSchemas::append() -> ModuleHandle {
    auto const index{static_cast<std::uint32_t>(settings.size())};
    assert(index < 0x00fffffe);
    lispb::detail::append_defaults(settings, declarations, s7_constructors);
    return ModuleHandle{(static_cast<std::uint32_t>(LanguageKeyword::schema_module) << 24) |
                        (index + 1)};
}

}
