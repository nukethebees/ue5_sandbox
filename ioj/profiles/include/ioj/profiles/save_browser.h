#pragma once

#include <ioj/profiles/profile_class.h>
#include <ioj/profiles/profile_report.h>

#include <expected>
#include <optional>
#include <string>

namespace ioj {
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

auto make_report(ProfileClass const& profile) -> ProfileReport;
}
