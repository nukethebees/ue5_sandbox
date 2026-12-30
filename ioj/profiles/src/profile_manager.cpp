#include <ioj/profiles/profile_manager.h>

#include <ioj/ascii.h>
#include <ioj/constrained_strings.h>
#include <ioj/profiles/profile_class.h>
#include <ioj/profiles/profile_id.h>
#include <ioj/profiles/progression.h>
#include <ioj/profiles/timestamp.h>

#include <algorithm>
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

void ProfileManager::publish(ProfileClass profile) {
    auto const& id{profile.profile_id.ref()};
    if (!std::ranges::contains(profile_ids_, id)) {
        profile_ids_.push_back(id);
        std::ranges::sort(profile_ids_);
    }
    active_ = std::move(profile);
}
auto ProfileManager::create_and_select(ProfileClass profile) -> std::expected<void, std::string> {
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
    if (!valid_profile_file_id(display_name) ||
        ioj::equals_ignore_case(display_name, save_profile_manager::test_profile_id)) {
        return {.result = CreateProfileResult::invalid_name};
    }
    if (std::ranges::any_of(profile_ids_, [&](auto const& id) {
            return ioj::equals_ignore_case(id, display_name);
        })) {
        return {.result = CreateProfileResult::duplicate_name};
    }

    auto saved{create_and_select({.profile_id = NonEmptyString::make(display_name),
                                  .display_name = NonEmptyString::make(display_name),
                                  .created_at = current_timestamp()})};
    if (!saved) {
        return {.error = std::move(saved.error())};
    }
    return {.result = CreateProfileResult::succeeded, .profile_id = std::move(display_name)};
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
        active_.score_records.remove_suffix(1);
        return std::unexpected{std::move(saved.error())};
    }

    return best;
}
auto ProfileManager::reset_test_profile(std::span<ScoreRecord const> records)
    -> std::expected<void, std::string> {
    auto const& id{save_profile_manager::test_profile_id};
    ProfileClass profile{.profile_id = NonEmptyString::make(id),
                         .display_name = NonEmptyString::make(id),
                         .created_at =
                             records.empty() ? current_timestamp() : records.front().date};
    profile.score_records.push_back(records);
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
