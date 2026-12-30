#include <ioj/ascii.h>
#include <ioj/expected.h>
#include <ioj/levels/campaign_validation.h>

#include <algorithm>
#include <cstdint>
#include <format>
#include <span>

namespace ioj::levels {
auto validate_campaign(CampaignDefinition const& definition) -> std::expected<void, Diagnostics> {
    Diagnostics diagnostics;
    if (definition.id.empty()) {
        diagnostics.add(
            DiagnosticCode::MissingCampaignId, "campaign.id", "Campaign has no stable id");
    }
    if (ioj::blank(definition.title)) {
        diagnostics.add(DiagnosticCode::MissingTitle, "campaign.title", "Campaign has no title");
    }
    if (definition.level_ids.empty()) {
        diagnostics.add(
            DiagnosticCode::MissingCampaignLevels, "campaign.level-ids", "Campaign has no levels");
    }

    auto const count{definition.level_ids.size()};
    for (std::uint32_t index{}; index < count; ++index) {
        auto const& id{definition.level_ids[index]};
        if (id.empty() || std::ranges::contains(std::span{definition.level_ids}.first(index), id)) {
            diagnostics.add(id.empty() ? DiagnosticCode::MissingLevelId
                                       : DiagnosticCode::DuplicateCampaignLevel,
                            std::format("campaign.level-ids[{}]", index),
                            std::format("Level id '{}' is empty or duplicated", id.value));
        }
    }
    if (!diagnostics.errors.empty()) {
        return ioj::err<std::expected<void, Diagnostics>>(std::move(diagnostics));
    }
    return {};
}
}
