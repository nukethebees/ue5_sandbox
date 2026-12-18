#include <lispb/setting_categories.h>

#include <cassert>

namespace lispb {

auto SettingCategories::append() -> SettingCategoryId {
    auto const index{static_cast<std::uint32_t>(name.size())};
    name.push_back({});
    label.push_back({});

    return SettingCategoryId{index + 1};
}

}
