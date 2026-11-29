#pragma once

#include <ioj/host/message_views.h>
#include <ioj/system_capabilities.h>

#include <utility>
#include <vector>

namespace ioj {
class ATestBatchOrchestrator;
}
namespace ioj::host {
struct UnrealEndpoint {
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
    void hit(MenuTarget value) { append(UnrealMessageKind::Hit, outgoing_.hits, std::move(value)); }
    void pause_interaction(PauseWidgetEvent value) {
        append(UnrealMessageKind::PauseInteraction, outgoing_.pause_events, value);
    }
    void player_action(PlayerAction value) {
        append(UnrealMessageKind::Action, outgoing_.actions, value);
    }
    void edit_setting(SettingChange value) {
        append(UnrealMessageKind::Setting, outgoing_.settings, value);
    }
    void edit_text(MenuTextEdit value) {
        append(UnrealMessageKind::EditText, outgoing_.edits, std::move(value));
    }
    void request_simulation_mode(levels::LaunchMode value) {
        append(UnrealMessageKind::SimulationMode, outgoing_.simulation_modes, value);
    }
    void viewport_applied(ViewportResult value) {
        append(UnrealMessageKind::ViewportApplied, outgoing_.viewport_results, value);
    }
    void settings_applied(SettingsApplied value) {
        append(UnrealMessageKind::Applied, outgoing_.settings_results, std::move(value));
    }
    void level_initialized(std::string value) {
        append(UnrealMessageKind::LevelInitialized, outgoing_.level_results, std::move(value));
    }
    void send(UnrealMessageKind kind) { outgoing_.order.push_back({kind, 0}); }

  private:
    static auto synchronize_viewport(ViewportUpdate const& update) -> bool;
    void append(UnrealMessageKind kind, auto& payloads, auto&& value) {
        auto const index{payloads.size()};
        payloads.push_back(std::forward<decltype(value)>(value));
        outgoing_.order.push_back({kind, index});
    }

    UnrealMessageStorage outgoing_;
    MessageViews views_;
    MenuPresentation menu_;
    PlayerSettingsView settings_;
    KeyboardLayout keyboard_;
    SystemCapabilities capabilities_;
    std::vector<ScreenResolution> resolutions_;
    std::string menu_error_;
    ATestBatchOrchestrator* level_world_{};
};
}
