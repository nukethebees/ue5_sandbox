#include <lispb/schema/declarations/setting_control_schemas.h>

#include "schema_columns.h"

#include <lispb/language_keyword.h>

#include <cassert>

namespace lispb {

auto SettingControlSchemas::append() -> SettingControlId {
    auto const index{static_cast<std::uint32_t>(kind.size())};
    kind.push_back(LanguageKeyword::toggle);
    lispb::detail::append_defaults(
        options_provider, availability_provider, minimum, maximum, step, custom_row);

    return SettingControlId{index + 1};
}

}
