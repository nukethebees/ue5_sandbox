#include <lispb/schema/declarations/setting_schemas.h>

#include "schema_columns.h"

#include <cassert>

namespace lispb {

auto SettingSchemas::append() -> SettingId {
    auto const index{static_cast<std::uint32_t>(name.size())};
    device.push_back(lispb::LanguageKeyword::shared);
    lispb::detail::append_defaults(
        span, name, label, tooltip, category, packed_storage, value_type, control);

    return SettingId{index + 1};
}

}
