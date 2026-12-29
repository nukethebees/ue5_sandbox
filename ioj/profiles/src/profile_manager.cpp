#include <ioj/profiles/profile_manager.h>

#include <ioj/ascii.h>
#include <ioj/constrained_strings.h>
#include <ioj/profiles/profile_id.h>
#include <ioj/profiles/progression.h>
#include <ioj/profiles/timestamp.h>

#include <algorithm>
#include <format>
#include <utility>

namespace ioj {
namespace save_profile_manager {
void trim(std::string& value) {
    auto const first{value.find_first_not_of(" \t\n\r")};
    if (first == std::string::npos) {
        value.clear();
        return;
    }
    value = value.substr(first, value.find_last_not_of(" \t\n\r") - first + 1);
}
inline std::string const test_profile_id{"Test Profile"};
}

void ProfileManager::publish(ProfileSnapshot profile) {
    auto const& id{profile.metadata.profile_id.ref()};
    if (!std::ranges::contains(profile_ids_, id)) {
        profile_ids_.push_back(id);
        std::ranges::sort(profile_ids_);
    }
    active_ = std::move(profile);
}
auto ProfileManager::create_and_select(ProfileSnapshot profile)
    -> std::expected<void, std::string> {
    if (auto saved{save_and_select(profile)}; !saved) {
        return saved;
    }
    publish(std::move(profile));
    return {};
}

auto ProfileManager::create_profile(std::string display_name) -> CreateProfileResponse {
    save_profile_manager::trim(display_name);
    if (display_name.empty()) {
        return {.result = CreateProfileResult::empty_name};
    }
    if (display_name.size() > max_profile_name_length) {
        return {.result = CreateProfileResult::name_too_long};
    }
    if (std::ranges::any_of(profile_ids_, [&](auto const& id) {
            return ioj::equals_ignore_case(profile_display_name(id), display_name);
        })) {
        return {.result = CreateProfileResult::duplicate_name};
    }

    auto id{std::format("{}--{}", display_name, make_profile_id())};
    if (!valid_profile_file_id(id)) {
        return {.result = CreateProfileResult::invalid_name};
    }
    if (std::ranges::contains(profile_ids_, id)) {
        return {.error = "Profile ID already exists"};
    }
    auto saved{create_and_select(
        {.metadata = {.profile_id = NonEmptyString::make(id),
                      .display_name = NonEmptyString::make(std::move(display_name)),
                      .created_at = current_timestamp()}})};
    if (!saved) {
        return {.error = std::move(saved.error())};
    }
    return {.result = CreateProfileResult::succeeded, .profile_id = std::move(id)};
}
auto ProfileManager::activate_profile(std::string const& id) -> std::expected<void, std::string> {
    if (id == active_profile_id()) {
        return {};
    }

    auto latest{load_profile(id)};
    if (!latest) {
        return std::unexpected{std::move(latest.error())};
    }
    if (auto selected{select(id)}; !selected) {
        return selected;
    }
    publish(std::move(*latest));
    return {};
}
auto ProfileManager::append_score_record(ScoreRecord const& record)
    -> std::expected<bool, std::string> {
    bool best{};
    if (record.outcome == LevelOutcome::Victory) {
        auto const progress{summarize_level_progress(levels::LevelId{record.level_name.ref()},
                                                     active_.score_records)};
        best = progress.best_completion_time_seconds < 0.f ||
               record.time_seconds < progress.best_completion_time_seconds;
    }

    active_.score_records.push_back(record);
    if (auto saved{save(active_)}; !saved) {
        active_.score_records.pop_back();
        return std::unexpected{std::move(saved.error())};
    }

    return best;
}
auto ProfileManager::reset_test_profile(std::span<ScoreRecord const> records)
    -> std::expected<void, std::string> {
    auto const& id{save_profile_manager::test_profile_id};
    ProfileSnapshot profile{
        .metadata = {.profile_id = NonEmptyString::make(id),
                     .display_name = NonEmptyString::make(save_profile_manager::test_profile_id),
                     .created_at = records.empty() ? current_timestamp() : records.front().date},
        .score_records = {records.begin(), records.end()}};
    if (id == active_profile_id()) {
        if (auto saved{save(profile)}; !saved) {
            return saved;
        }
        publish(std::move(profile));
        return {};
    }
    if (!std::ranges::contains(profile_ids_, id)) {
        return create_and_select(std::move(profile));
    }
    auto previous{load_profile(id)};
    if (!previous) {
        return std::unexpected{std::move(previous.error())};
    }
    if (auto saved{save(profile)}; !saved) {
        return saved;
    }
    if (auto selected{select(id)}; !selected) {
        if (auto restored{save(*previous)}; !restored) {
            selected.error() += "; " + restored.error();
        }
        return selected;
    }
    publish(std::move(profile));
    return {};
}
}
