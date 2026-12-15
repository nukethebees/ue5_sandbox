#include "app/application.h"
#include "app/application_errors.h"
#include "app/application_work.h"
#include <ioj/menu/player_menu.h>
#include <ioj/profiles/create_profile_result.h>
#include <ioj/profiles/profile_manager.h>
#include <ioj/profiles/sample_profile_records.h>
#include <ioj/profiles/save_browser.h>

#include <cstdio>
#include <expected>
#include <print>
#include <ranges>
#include <string>
#include <utility>
#include <vector>

namespace ioj {
/* **************************************** */
// Profiles
/* **************************************** */
void Application::profile_action(MenuControl action) {
    using Result = profiles::CreateProfileResult;
    auto result{Result::succeeded};
    std::string detail;
    switch (action) {
        case MenuControl::ConfirmCreate: {
            auto created{profiles_.create_profile(menu_.profile_display_name())};
            result = created.result;
            detail = std::move(created.error);
            if (result == Result::succeeded) {
                menu_.select_profile_page(ProfilePage::Browse);
            }
            break;
        }
        case MenuControl::ActivateProfile:
            if (auto saved{profiles_.activate_profile(menu_.presentation().selected_profile_id)};
                !saved) {
                detail = std::move(saved.error());
                result = Result::persistence_failed;
            }
            break;
        case MenuControl::ResetProfile:
#if IOJ_SHIPPING
            return;
#else
            if (auto saved{profiles_.reset_test_profile(profiles::sample_profile_records())};
                !saved) {
                detail = std::move(saved.error());
                result = Result::persistence_failed;
            }
            break;
#endif
        case MenuControl::RefreshProfiles:
            if (auto loaded{profiles_.refresh()}; !loaded) {
                detail = std::move(loaded.error());
                result = Result::persistence_failed;
            }
            break;
        default:
            std::unreachable();
    }
    if (result == Result::succeeded) {
        profile_browser_.invalidate();
        if (action != MenuControl::RefreshProfiles) {
            menu_.select_profile(profiles_.active_profile_id());
        }
    } else if (result == Result::persistence_failed && action != MenuControl::ConfirmCreate) {
        auto const reason{action == MenuControl::RefreshProfiles ? ApplicationError::OpenProfiles
                                                                 : ApplicationError::SaveProfile};
        show_error(reason, std::move(detail));
    } else if (result == Result::persistence_failed) {
        auto const error{errors_.add(ApplicationError::SaveProfile, std::move(detail))};
        std::println(stderr, "{}", errors_.message(error));
    }
    publish_profiles();
}
void Application::publish_profiles() {
    auto const& menu{menu_.presentation()};
    auto const profile_ids{profiles_.profile_ids()};
    auto const& active_profile_id{profiles_.active_profile_id()};
    menu_.replace_profiles(std::vector(std::from_range, profile_ids), active_profile_id);
    if (!menu.selected_profile_id.empty()) {
        if (auto report{profile_browser_.load_profile_report(profiles_, menu.selected_profile_id)};
            !report) {
            std::println(stderr, "{}", report.error());
        }
    }
    std::vector<std::string> outcome_ids;
    if (auto const* report{profile_browser_.loaded_profile_report()};
        report && report->metadata.profile_id.ref() == menu.selected_profile_id) {
        for (auto const& row : report->outcomes) {
            outcome_ids.push_back(row.outcome_id);
        }
    }
    menu_.replace_outcomes(std::move(outcome_ids));
}
}
