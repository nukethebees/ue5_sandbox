#pragma once

#include <ioj/profiles/profile_metadata.h>
#include <ioj/profiles/profile_report.h>
#include <ioj/profiles/score_record.h>

#include <expected>
#include <optional>
#include <span>
#include <string>

namespace ioj::profiles {
class ProfileManager;

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
class SaveGameBrowser {
  public:
    void invalidate();
    auto load_profile_report(ProfileManager const& manager, std::string const& profile_id)
        -> std::expected<void, std::string>;
    auto loaded_profile_report() const -> ProfileReport const*;
  private:
    std::optional<ProfileReport> loaded_report_{};
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

auto make_report(ProfileMetadata metadata, std::span<ScoreRecord const> records) -> ProfileReport;
}
