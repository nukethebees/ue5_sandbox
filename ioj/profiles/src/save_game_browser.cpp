#include <ioj/display_name.h>
#include <ioj/kill_count.h>
#include <ioj/profiles/profile_class.h>
#include <ioj/profiles/profile_manager.h>
#include <ioj/profiles/save_browser.h>

#include <algorithm>
#include <format>
#include <limits>
#include <utility>
#include <vector>

namespace ioj {
void SaveGameBrowser::invalidate() {
    loaded_report_.reset();
}
auto SaveGameBrowser::load_profile_report(ProfileManager const& manager,
                                          std::string const& profile_id)
    -> std::expected<void, std::string> {
    if (loaded_report_ && loaded_report_->profile_id.ref() == profile_id) {
        return {};
    }

    if (profile_id == manager.active_profile_id()) {
        loaded_report_ = make_report(manager.active_profile());
        return {};
    }

    auto profile{manager.load_profile(profile_id)};
    if (!profile) {
        loaded_report_.reset();
        return std::unexpected{std::move(profile.error())};
    }
    loaded_report_ = make_report(*profile);
    return {};
}
auto SaveGameBrowser::loaded_profile_report() const -> ProfileReport const* {
    return loaded_report_ ? &*loaded_report_ : nullptr;
}
auto make_report(ProfileClass const& profile) -> ProfileReport {
    auto const& records{profile.score_records};
    ProfileReport report{
        .profile_id = profile.profile_id,
        .display_name = profile.display_name,
        .created_at = profile.created_at,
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
            .outcome = record.outcome,
        });
    }
    return report;
}
}
