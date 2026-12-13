#pragma once

#include <ioj/levels/campaign_definition.h>
#include <ioj/levels/level_catalog_category.h>
#include <ioj/levels/level_metadata.h>
#include <ioj/profiles/completion_indicator_state.h>
#include <ioj/profiles/level_progress_summary.h>
#include <ioj/profiles/unlock_status.h>

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace ioj::presentation {
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-bool-member"
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
struct LevelListing {
    std::string path;
    std::string script;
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
    std::string directory;
    std::string error;
    std::vector<LevelListing> levels;
    std::vector<levels::CampaignDefinition> campaigns;
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-bool-member"
#endif
struct UnlockCriterionView {
    std::string_view level_id;
    bool satisfied;
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-bool-member"
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
struct LevelListingView {
    std::string_view path;
    std::string_view script;
    std::string_view error;
    std::optional<levels::LevelMetadataView> metadata;
    levels::authoring::LevelCatalogCategory category;
    std::size_t team_count;
    std::size_t entity_count;
    profiles::LevelProgressSummary progress;
    profiles::CompletionIndicatorState indicator;
    std::span<UnlockCriterionView const> prerequisites;
    bool unlocked;
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
struct CampaignView {
    std::string_view id;
    std::string_view title;
    std::span<std::string_view const> level_ids;
};
struct LevelCatalogView {
    std::string_view directory;
    std::string_view error;
    std::span<LevelListingView const> levels;
    std::span<CampaignView const> campaigns;
};
}
