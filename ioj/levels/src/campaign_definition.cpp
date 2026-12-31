#include <ioj/ascii.h>
#include <ioj/levels/campaign_validation.h>
#include <ioj/require.h>

#include <algorithm>
#include <cstdint>
#include <span>

namespace ioj::levels {
void validate_campaign(CampaignDefinition const& definition) {
    require(!definition.id.empty(), "Campaign has no stable id");
    require(!ioj::blank(definition.title), "Campaign has no title");
    require(!definition.level_ids.empty(), "Campaign has no levels");

    auto const count{definition.level_ids.size()};
    for (std::uint32_t index{}; index < count; ++index) {
        auto const& id{definition.level_ids[index]};
        require(!id.empty() &&
                    !std::ranges::contains(std::span{definition.level_ids}.first(index), id),
                "Campaign level id is empty or duplicated");
    }
}
}
