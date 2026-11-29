#include <ioj/profiles/save_browser.h>

#include <ioj/display_name.h>
#include <ioj/kill_count.h>
#include <ioj/profiles/profile_manager.h>

#include <algorithm>
#include <format>
#include <limits>
#include <utility>
#include <vector>

namespace ioj::profiles {
void SaveGameBrowser::invalidate() {
    loaded_report_.reset();
}
auto SaveGameBrowser::load_profile_report(ProfileManager const& manager,
                                          std::string const& profile_id)
    -> std::expected<void, std::string> {
    if (loaded_report_ && loaded_report_->metadata.profile_id.ref() == profile_id) {
        return {};
    }

    if (profile_id == manager.active_profile_id()) {
        loaded_report_ = make_report(manager.active_metadata(), manager.active_records());
        return {};
    }

    auto profile{manager.load_profile(profile_id)};
    if (!profile) {
        loaded_report_.reset();
        return std::unexpected{std::move(profile.error())};
    }
    loaded_report_ = make_report(std::move(profile->metadata), profile->score_records);
    return {};
}
auto SaveGameBrowser::loaded_profile_report() const -> ProfileReport const* {
    return loaded_report_ ? &*loaded_report_ : nullptr;
}
auto make_report(ProfileMetadata metadata, std::span<ScoreRecord const> records) -> ProfileReport {
    ProfileReport report{
        .metadata = std::move(metadata),
        .last_played_at = records.empty() ? Timestamp{} : records.front().date,
    };
    auto const count{records.size()};
    report.outcomes.reserve(count);
    for (std::size_t index{}; index < count; ++index) {
        auto const& record{records[index]};
        report.last_played_at = std::max(report.last_played_at, record.date);
        report.total_simulation_duration_seconds += record.time_seconds.get();
        report.total_kills +=
            std::min(record.kills, std::numeric_limits<KillCount>::max() - report.total_kills);
        report.outcomes.push_back({
            .outcome_id = std::format("{}_{}", record.level_name, index),
            .display_name = format_level_display_name(record.level_name.ref()),
            .completed_at = record.date,
            .simulation_duration_seconds = record.time_seconds,
            .kills = record.kills,
            .result = std::string{to_serialized_string(record.outcome)},
            .statistics = {{"End reason", std::string{to_serialized_string(record.end_reason)}}},
        });
    }
    return report;
}
}
