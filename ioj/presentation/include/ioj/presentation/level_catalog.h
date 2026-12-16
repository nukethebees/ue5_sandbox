#pragma once

#include <ioj/levels/campaign_definition.h>
#include <ioj/levels/level_catalog_category.h>
#include <ioj/levels/level_metadata.h>
#include <ioj/profiles/completion_indicator_state.h>
#include <ioj/profiles/level_progress_summary.h>
#include <ioj/profiles/unlock_status.h>
#include <ioj/s7/sources.h>

#include <optional>
#include <string>
#include <vector>

namespace ioj::presentation {
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-bool-member"
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
struct LevelListing {
    s7::S7FileIndex source{s7::S7FileIndex::Invalid};
    std::string error;
    std::optional<levels::LevelMetadata> metadata;
    levels::authoring::LevelCatalogCategory category{};
    std::size_t team_count{};
    std::size_t entity_count{};
    profiles::LevelProgressSummary progress{};
    profiles::CompletionIndicatorState indicator{};
    profiles::UnlockStatus prerequisites{};
    bool unlocked{};
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
struct LevelCatalog {
    std::string error;
    std::vector<LevelListing> levels;
    std::vector<levels::CampaignDefinition> campaigns;
};
}
