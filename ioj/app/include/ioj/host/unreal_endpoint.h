#pragma once

#include <ioj/diagnostics.h>
#include <ioj/enum_strings.h>
#include <ioj/host/message_storage.h>
#include <ioj/host/message_views.h>
#include <ioj/host/messages.h>
#include <ioj/settings/game_setting_value_type.h>
#include <ioj/settings/game_settings.h>
#include <ioj/system_capabilities.h>

#include <format>
#include <memory_resource>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace ioj {
class ATestBatchOrchestrator;
}
namespace ioj::host {
struct UnrealEndpoint {
    explicit UnrealEndpoint(std::pmr::memory_resource& memory = *std::pmr::get_default_resource())
        : outgoing_{memory}
        , views_{memory}
        , resolutions_{&memory} {}

    auto menu() const -> MenuPresentation const& { return menu_; }
    auto settings() const -> PlayerSettingsView const& { return settings_; }
    auto keyboard() const -> KeyboardLayout const& { return keyboard_; }
    auto capabilities() const -> SystemCapabilities const& { return capabilities_; }
    auto resolutions() const -> std::span<ScreenResolution const> { return resolutions_; }
    auto launch_error() const -> std::string_view { return menu_error_; }
    void level_world_ready(ATestBatchOrchestrator& actor);
    void release_world(ATestBatchOrchestrator& actor);
    void receive(NativeMessages const& messages);
    void clear() {
        views_.clear();
        outgoing_.with_columns([](auto&... columns) { (columns.clear(), ...); });
    }
    auto messages() -> UnrealMessages {
        return outgoing_.with_columns([this](auto const&... columns) -> UnrealMessages {
            return {views_.column(columns)...};
        });
    }
    void hit(MenuTarget const& value) { append(UnrealMessageKind::Hit, outgoing_.hits, value); }
    void pause_interaction(PauseWidgetEvent value) {
        append(UnrealMessageKind::PauseInteraction, outgoing_.pause_events, value);
    }
    void player_action(PlayerAction value) {
        append(UnrealMessageKind::Action, outgoing_.actions, value);
    }
    template <typename T>
    void edit_setting(GameSetting setting, T value) {
        auto const& descriptor{game_setting_descriptor(setting)};
        constexpr auto received{game_setting_value_type(std::type_identity<T>{})};
        if (descriptor.value_type != received) {
            fatal_error(std::format("Cannot enqueue {}: expected {}, received {}",
                                    descriptor.label,
                                    to_string(descriptor.value_type),
                                    to_string(received)));
        }

        auto const index{append_message_payload(outgoing_.setting_values(value), value)};
        outgoing_.order.push_back({UnrealMessageKind::Setting, setting, index});
    }
    void edit_text(MenuTextEdit&& value) {
        append(UnrealMessageKind::EditText, outgoing_.edits, std::move(value));
    }
    void viewport_applied(ViewportResult value) {
        append(UnrealMessageKind::ViewportApplied, outgoing_.viewport_results, value);
    }
    void settings_applied(SettingsApplied&& value) {
        append(UnrealMessageKind::Applied, outgoing_.settings_results, std::move(value));
    }
    void level_initialized(std::string&& value) {
        append(UnrealMessageKind::LevelInitialized, outgoing_.level_results, std::move(value));
    }
    void refresh_catalog() { send(UnrealMessageKind::RefreshCatalog); }
    void refresh_profiles() { send(UnrealMessageKind::RefreshProfiles); }
    void reset_test_profile() { send(UnrealMessageKind::ResetTestProfile); }
    void main_menu_ready() { send(UnrealMessageKind::MainMenuReady); }
    void main_menu_failed() { send(UnrealMessageKind::MainMenuFailed); }
    void critical_error() { send(UnrealMessageKind::CriticalError); }
    void exit_requested() { send(UnrealMessageKind::ExitRequested); }

  private:
    void send(UnrealMessageKind kind) { outgoing_.order.push_back({.kind = kind, .index = 0}); }
    static auto synchronize_viewport(ViewportUpdate const& update) -> bool;
    void append(UnrealMessageKind kind, auto& payloads, auto&& value) {
        auto const index{append_message_payload(payloads, std::forward<decltype(value)>(value))};
        outgoing_.order.push_back({.kind = kind, .index = index});
    }

    UnrealMessageStorage outgoing_;
    MessageViews views_;
    MenuPresentation menu_;
    PlayerSettingsView settings_;
    KeyboardLayout keyboard_;
    SystemCapabilities capabilities_;
    std::pmr::vector<ScreenResolution> resolutions_;
    std::string menu_error_;
    ATestBatchOrchestrator* level_world_{};
};
}
