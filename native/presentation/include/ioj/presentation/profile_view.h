#pragma once

#include <ioj/kill_count.h>
#include <ioj/profiles/profile_report.h>
#include <ioj/profiles/timestamp.h>

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace ioj::presentation {
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
struct ProfilePresentation {
    std::string active_profile_id;
    std::vector<std::string> profile_ids;
    std::optional<profiles::ProfileReport> report;
    std::string error;
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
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
    std::string_view display_name;
    profiles::Timestamp created_at;
    profiles::Timestamp last_played_at;
    double total_simulation_duration_seconds;
    KillCount total_kills;
    std::span<LevelOutcomeView const> outcomes;
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
struct ProfileView {
    std::string_view active_profile_id;
    std::span<std::string_view const> profile_ids;
    std::optional<ProfileReportView> report;
    std::string_view error;
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
}
