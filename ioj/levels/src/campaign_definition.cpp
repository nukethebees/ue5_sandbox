#include <ioj/ascii.h>
#include <ioj/expected.h>
#include <ioj/levels/campaign_validation.h>

#include <algorithm>
#include <format>
#include <span>

namespace ioj::levels {
auto validate_campaign(CampaignDefinition const& definition) -> std::expected<void, Diagnostics> {
    Diagnostics errors;
    if (definition.id.empty()) {
        errors.emplace_back(
            DiagnosticCode::MissingCampaignId, "campaign.id", "Campaign has no stable id");
    }
    if (ioj::blank(definition.title)) {
        errors.emplace_back(
            DiagnosticCode::MissingTitle, "campaign.title", "Campaign has no title");
    }
    if (definition.level_ids.empty()) {
        errors.emplace_back(
            DiagnosticCode::MissingCampaignLevels, "campaign.level-ids", "Campaign has no levels");
    }

    auto const count{definition.level_ids.size()};
    for (std::size_t index{}; index < count; ++index) {
        auto const& id{definition.level_ids[index]};
        if (id.empty() || std::ranges::contains(std::span{definition.level_ids}.first(index), id)) {
            errors.emplace_back(id.empty() ? DiagnosticCode::MissingLevelId
                                           : DiagnosticCode::DuplicateCampaignLevel,
                                std::format("campaign.level-ids[{}]", index),
                                std::format("Level id '{}' is empty or duplicated", id.value));
        }
    }
    if (!errors.empty()) {
        return ioj::err<std::expected<void, Diagnostics>>(std::move(errors));
    }
    return {};
}
}
