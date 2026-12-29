#pragma once
#include <ioj/profiles/create_profile_response.h>
#include <ioj/profiles/profile_class.h>
#include <ioj/profiles/score_record.h>

#include <cstdint>
#include <expected>
#include <filesystem>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace ioj {
class ProfileManager {
  public:
    static constexpr std::int32_t max_profile_name_length{32};

    static auto open(std::filesystem::path const& root, std::filesystem::path const& script_root)
        -> std::expected<ProfileManager, std::string>;
    auto refresh() -> std::expected<void, std::string>;
    auto profile_ids() const -> std::span<std::string const> { return profile_ids_; }
    auto active_profile() const -> ProfileClass const& { return active_; }
    auto active_profile_id() const -> std::string const& { return active_.profile_id.ref(); }
    auto active_records() const -> std::span<ScoreRecord const> { return active_.score_records; }

    auto create_profile(std::string display_name) -> CreateProfileResponse;
    auto activate_profile(std::string const& id) -> std::expected<void, std::string>;
    auto load_profile(std::string const& id) const -> std::expected<ProfileClass, std::string>;
    // A successful append reports whether this run set a new best completion time.
    auto append_score_record(ScoreRecord const& record) -> std::expected<bool, std::string>;
    auto reset_test_profile(std::span<ScoreRecord const> records)
        -> std::expected<void, std::string>;
  private:
    ProfileManager(std::filesystem::path root,
                   std::filesystem::path script_root,
                   std::vector<std::string> profile_ids,
                   ProfileClass active)
        : root_{std::move(root)}
        , script_root_{std::move(script_root)}
        , profile_ids_{std::move(profile_ids)}
        , active_{std::move(active)} {}
    auto save(ProfileClass const& profile) const -> std::expected<void, std::string>;
    auto select(std::string const& id) const -> std::expected<void, std::string>;
    auto save_and_select(ProfileClass const& profile) const -> std::expected<void, std::string>;
    auto create_and_select(ProfileClass profile) -> std::expected<void, std::string>;
    void publish(ProfileClass profile);

    std::filesystem::path root_;
    std::filesystem::path script_root_;
    std::vector<std::string> profile_ids_;
    ProfileClass active_;
};
}
