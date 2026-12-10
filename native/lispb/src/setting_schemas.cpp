#include <lispb/schema/declarations/setting_schemas.h>

#include "schema_columns.h"

#include <cassert>

namespace lispb::codegen {

auto SettingSchemas::index(SettingId id) const -> std::uint32_t {
    auto const row{Indexing::offset(id)};
    assert(row < name.size());
    return row;
}
auto SettingSchemas::append() -> SettingId {
    auto const index{static_cast<std::uint32_t>(name.size())};
    name.push_back({});
    label.push_back({});
    tooltip.push_back({});
    category.push_back({});
    packed_storage.push_back({});
    value_type.push_back({});
    device.push_back(SettingDevice::shared);
    control.push_back({});
    return SettingId{index + 1};
}
void SettingSchemas::clear() {
    detail::clear_schema_columns(
        name, label, tooltip, category, packed_storage, value_type, device, control);
}

}
