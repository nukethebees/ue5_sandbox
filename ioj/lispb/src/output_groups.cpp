#include <lispb/schema/declarations/output_groups.h>

#include "schema_columns.h"

#include <lispb/language_keyword.h>

#include <cassert>

namespace lispb {

auto OutputGroups::append() -> ModuleHandle {
    auto const index{static_cast<std::uint32_t>(settings.size())};
    assert(index < 0x00fffffe);

    lispb::detail::append_defaults(settings, declarations);
    return ModuleHandle{(static_cast<std::uint32_t>(LanguageKeyword::export_cpp) << 24) |
                        (index + 1)};
}

}
