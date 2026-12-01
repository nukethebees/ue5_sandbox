#include "player/application.h"
#include "player/application_errors.h"
#include "player/application_work.h"
#include "player/native_endpoint.h"
#include "player/window.h"
#include <ioj/host/messages.h>
#include <ioj/menu/player_menu.h>
#include <ioj/settings/game_settings_edit_state.h>
#include <ioj/settings/player_settings.h>

#include <expected>
#include <string>
#include <utility>

namespace ioj {
/* **************************************** */
// Preferences and display confirmation
/* **************************************** */
void Application::apply_preferences() {
    auto& draft{menu_.settings_draft()};
    auto const& menu{menu_.presentation()};
    auto const category{settings_category(menu.page)};
    if (!category || menu.transaction == SettingsTransaction::Saving || !draft.is_dirty()) {
        return;
    }
    auto const& values{draft.pending()};
    auto const& applied{draft.applied()};
    if (menu.transaction != SettingsTransaction::ConfirmDisplay &&
        *category == GameSettingCategory::Video &&
        (values.video.window_mode != applied.video.window_mode ||
         values.video.resolution != applied.video.resolution)) {
        auto result{
            window_.preview({values.video.window_mode, values.video.resolution}, endpoint_)};
        if (!result) {
            show_error(ApplicationError::ConfigureWindow, std::move(result.error()));
            menu_.set_transaction(SettingsTransaction::Editing);
            if (window_.has_preview()) {
                revert_display(host::ViewportOperation::Rollback);
            }
        } else {
            menu_.set_transaction(SettingsTransaction::Saving);
        }
        present_menu({menu.focus, MenuOperation::Focus});
        return;
    }
    menu_.set_transaction(SettingsTransaction::Saving);
    endpoint_.present_menu(menu);
    if (*category == GameSettingCategory::Video || *category == GameSettingCategory::Audio) {
        endpoint_.apply_settings({host::PreferenceOperation::Save, *category, values});
        return;
    }
    finish_preferences({host::PreferenceOperation::Save, *category, {}});
}
void Application::revert_display(host::ViewportOperation operation) {
    auto result{window_.revert_preview(endpoint_, operation)};
    if (result) {
        menu_.set_transaction(SettingsTransaction::Saving);
    } else {
        show_error(ApplicationError::ConfigureWindow, std::move(result.error()));
        menu_.set_transaction(SettingsTransaction::ConfirmDisplay);
        menu_.restart_display_deadline();
    }
    present_menu({menu_.presentation().focus, MenuOperation::RefreshSettings});
}
auto Application::finish_viewport(host::ViewportResult result) -> ApplicationResult {
    using enum host::ViewportOperation;
    constexpr auto mismatch{"Slate or Unreal viewport differs from the host client area"};
    switch (result.operation) {
        case Show:
        case Resize:
            if (!result.synchronized) {
                return std::unexpected{
                    errors_.add(ApplicationError::SynchronizeViewport, mismatch)};
            }
            break;
        case Preview:
            if (!result.synchronized) {
                show_error(ApplicationError::SynchronizeViewport, mismatch);
                menu_.set_transaction(SettingsTransaction::Editing);
                revert_display(host::ViewportOperation::Rollback);
                break;
            }
            menu_.restart_display_deadline();
            menu_.set_transaction(SettingsTransaction::ConfirmDisplay);
            present_menu({menu_.presentation().focus, MenuOperation::Focus});
            break;
        case Revert:
        case Rollback:
            if (result.synchronized) {
                window_.finish_revert();
                if (result.operation == Revert) {
                    menu_.settings_draft().cancel();
                }
                menu_.set_transaction(SettingsTransaction::Editing);
            } else {
                show_error(ApplicationError::SynchronizeViewport, mismatch);
                menu_.set_transaction(SettingsTransaction::ConfirmDisplay);
                menu_.restart_display_deadline();
            }
            present_menu({menu_.presentation().focus, MenuOperation::RefreshSettings});
            break;
    }
    return {};
}
void Application::finish_preferences(host::SettingsAppliedView reply) {
    auto& draft{menu_.settings_draft()};
    if (reply.operation == host::PreferenceOperation::Restore) {
        if (!reply.error.empty()) {
            show_error(ApplicationError::ApplySettings, std::string{reply.error});
        }
        return;
    }
    auto const category{reply.category};
    auto const& values{draft.pending()};
    auto const& original{draft.applied()};
    ApplicationResult result;
    if (!reply.error.empty()) {
        result =
            std::unexpected{errors_.add(ApplicationError::ApplySettings, std::string{reply.error})};
    }
    if (result && category == GameSettingCategory::Video) {
        if (auto verified{window_.verify_preview()}; !verified) {
            result = std::unexpected{
                errors_.add(ApplicationError::ConfigureWindow, std::move(verified.error()))};
        }
    }
    if (result) {
        if (auto saved{settings_.save_category(category, values, original)}; !saved) {
            result = std::unexpected{
                errors_.add(ApplicationError::SaveSettings, std::move(saved.error()))};
        }
    }
    if (!result) {
        menu_.set_transaction(SettingsTransaction::Editing);
        if (category == GameSettingCategory::Video && window_.has_preview()) {
            revert_display(host::ViewportOperation::Rollback);
        }
        if (category == GameSettingCategory::Video || category == GameSettingCategory::Audio) {
            endpoint_.apply_settings({host::PreferenceOperation::Restore, category, original});
        }
        endpoint_.show_error(errors_.message(result.error()));
        present_menu({menu_.presentation().focus, MenuOperation::RefreshSettings});
    } else {
        switch (category) {
            case GameSettingCategory::Video:
                settings_.apply(values.video);
                window_.keep_preview(settings_);
                break;
            case GameSettingCategory::Audio:
                settings_.apply(values.audio);
                break;
            case GameSettingCategory::Controls:
                settings_.apply(values.controls);
                input_.refresh_bindings();
                break;
            default:
                break;
        }
        publish_settings();
        draft.begin(settings_.view().applied_values, settings_.view().defaults);
        work_.close_settings_prompt(menu_, SettingsPromptResult::Saved);
    }
}
void Application::publish_settings() {
    endpoint_.present_settings({settings_.view(), window_.supported_resolutions()});
}
}
