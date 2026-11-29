#pragma once
#include <ioj/profiles/merge_summary.h>
#include <ioj/profiles/profile_snapshot.h>

#include <expected>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace ioj::profiles {
class ProfileManager;

class ProfileStorage {
  public:
    static auto at(std::filesystem::path const& root) -> std::expected<ProfileStorage, std::string>;
    auto root() const -> std::filesystem::path const& { return root_; }
    auto profile_ids() const -> std::expected<std::vector<std::string>, std::string>;
    auto load(std::string const& id) const -> std::expected<ProfileSnapshot, std::string>;
    auto save(ProfileSnapshot const& profile) const -> std::expected<void, std::string>;
    auto selection() const -> std::expected<std::optional<std::string>, std::string>;
    auto select(std::string const& id) const -> std::expected<void, std::string>;
  private:
    friend class ProfileManager;
    explicit ProfileStorage(std::filesystem::path root)
        : root_{std::move(root)} {}
    auto create_and_select(ProfileSnapshot const& profile) const
        -> std::expected<void, std::string>;
    std::filesystem::path root_;
};

auto clone_profile_files(std::filesystem::path const& source_root,
                         std::filesystem::path const& destination_root)
    -> std::expected<void, std::string>;

auto merge_profile_files(std::span<std::filesystem::path const> sources,
                         std::span<std::string const> excluded_profiles,
                         std::filesystem::path const& destination)
    -> std::expected<MergeSummary, std::string>;
}
