#include "app/application.h"
#include "app/application_errors.h"
#include "app/application_work.h"
#include "app/native_endpoint.h"
#include "app/window.h"
#include <ioj/host/messages.h>
#include <ioj/menu/player_menu.h>
#include <ioj/settings/game_settings_edit_state.h>
#include <ioj/settings/player_settings.h>

#include <cstdio>
#include <expected>
#include <print>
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
    if (menu.transaction != SettingsTransaction::ConfirmDisplay &&
        *category == GameSettingCategory::Video && draft.has_display_edits()) {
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
        return;
    }
    menu_.set_transaction(SettingsTransaction::Saving);
    if (*category == GameSettingCategory::Video) {
        endpoint_.apply_settings({host::PreferenceOperation::Save, values.video});
        return;
    }
    finish_preferences(*category, {host::PreferenceOperation::Save, {}});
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
            break;
    }
    return {};
}
void Application::finish_preferences(GameSettingCategory category,
                                     host::SettingsAppliedView reply) {
    auto& draft{menu_.settings_draft()};
    if (reply.operation == host::PreferenceOperation::Restore) {
        if (!reply.error.empty()) {
            show_error(ApplicationError::ApplySettings, std::string{reply.error});
        }
        return;
    }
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
        if (category == GameSettingCategory::Video) {
            endpoint_.apply_settings({host::PreferenceOperation::Restore, original.video});
        }
        std::println(stderr, "{}", errors_.message(result.error()));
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
        draft.begin(settings_.view().applied_values, settings_.view().defaults);
        work_.close_settings_prompt(menu_, SettingsPromptResult::Saved);
    }
}

}
