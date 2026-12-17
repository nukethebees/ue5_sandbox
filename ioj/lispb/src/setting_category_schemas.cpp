#include <lispb/schema/declarations/setting_category_schemas.h>

#include <cassert>

namespace lispb {

auto SettingCategorySchemas::append() -> SettingCategoryId {
    auto const index{static_cast<std::uint32_t>(name.size())};
    name.push_back({});
    label.push_back({});

    return SettingCategoryId{index + 1};
}

}
