#pragma once
#include <ioj/file_manager.h>
#include <ioj/profiles/create_profile_response.h>
#include <ioj/profiles/profile_class.h>
#include <ioj/profiles/score_record.h>
#include <ioj/virtual_array.h>

#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace ioj {
class ProfileManager {
  public:
    static constexpr std::int32_t max_profile_name_length{32};

    static auto open(std::string_view root, std::string_view script_root)
        -> std::expected<ProfileManager, std::string>;
    auto refresh() -> std::expected<void, std::string>;
    auto profile_ids() const noexcept -> std::span<std::string const> { return profile_ids_; }
    auto active_profile() const noexcept -> ProfileClass const& { return active_; }
    auto active_profile_id() const noexcept -> std::string const& {
        return active_.profile_id.ref();
    }
    auto active_records() const noexcept -> std::span<ScoreRecord const> {
        return active_.score_records;
    }

    auto create_profile(std::string display_name) -> CreateProfileResponse;
    auto activate_profile(std::string const& id) -> std::expected<void, std::string>;
    auto load_profile(std::string const& id) -> std::expected<ProfileClass, std::string>;
    // A successful append reports whether this run set a new best completion time.
    auto append_score_record(ScoreRecord const& record) -> std::expected<bool, std::string>;
    auto reset_test_profile(std::span<ScoreRecord const> records)
        -> std::expected<void, std::string>;
  private:
    ProfileManager(FileManager files,
                   FileId root,
                   FileId script_root,
                   VirtualArray<std::string> profile_ids,
                   ProfileClass active)
        : files_{std::move(files)}
        , root_{root}
        , script_root_{script_root}
        , profile_ids_{std::move(profile_ids)}
        , active_{std::move(active)} {}
    auto save(ProfileClass const& profile) -> std::expected<void, std::string>;
    auto select(std::string const& id) -> std::expected<void, std::string>;
    auto save_and_select(ProfileClass const& profile) -> std::expected<void, std::string>;
    auto create_and_select(ProfileClass profile) -> std::expected<void, std::string>;
    void publish(ProfileClass profile);

    FileManager files_;
    FileId root_;
    FileId script_root_;
    VirtualArray<std::string> profile_ids_;
    ProfileClass active_;
};
}
