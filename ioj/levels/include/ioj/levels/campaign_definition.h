#pragma once

#include "ioj/levels/identifiers.h"
#include "ioj/s7/record_schema.h"
#include "ioj/virtual_array.h"

#include <array>
#include <string>
#include <string_view>
namespace ioj::levels {
struct CampaignDefinition {
    static constexpr std::array<std::string_view, 3> member_names{"id", "title", "level_ids"};
    CampaignId id{};
    std::string title{};
    VirtualArray<LevelId> level_ids{};
};
} // namespace ioj::levels
namespace ioj::s7 {
template <>
struct RecordSchema<levels::CampaignDefinition> {
    static constexpr std::string_view tag{"campaign"};
    static constexpr std::array<std::string_view, 3> field_names{"id", "title", "level-ids"};
};
} // namespace ioj::s7
