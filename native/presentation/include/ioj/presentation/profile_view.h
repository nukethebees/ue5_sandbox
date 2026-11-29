#pragma once

#include <ioj/profiles/profile_report.h>
#include <ioj/profiles/profile_summary.h>

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace ioj::presentation {
struct ProfilePresentation {
    std::string active_profile_id;
    std::vector<profiles::ProfileSummary> summaries;
    std::optional<profiles::ProfileReport> report;
};
struct ProfileSummaryView {
    std::string_view profile_id;
    std::string_view display_name;
    profiles::Timestamp created_at;
    profiles::Timestamp last_played_at;
    float total_simulation_duration_seconds;
    std::uint64_t total_kills;
    std::int32_t outcome_count;
};
struct OutcomeStatisticView {
    std::string_view label;
    std::string_view value;
};
struct LevelOutcomeView {
    std::string_view outcome_id;
    std::string_view display_name;
    profiles::Timestamp completed_at;
    float simulation_duration_seconds;
    KillCount kills;
    std::string_view result;
    std::span<OutcomeStatisticView const> statistics;
};
struct ProfileReportView {
    std::string_view profile_id;
    std::span<LevelOutcomeView const> outcomes;
};
struct ProfileView {
    std::string_view active_profile_id;
    std::span<ProfileSummaryView const> summaries;
    std::optional<ProfileReportView> report;
};
}
