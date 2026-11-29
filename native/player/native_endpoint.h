#pragma once

#include <ioj/host/game_host_api.h>
#include <ioj/host/message_views.h>

#include <cstddef>
#include <optional>
#include <utility>
#include <vector>

namespace ioj::host {
struct NativeEndpoint {
    auto publish() -> UnrealMessages const& {
        IojPlayer_Exchange(messages(), incoming_);
        clear();
        return incoming_;
    }
    void release_replies() {
        incoming_ = {};
        IojPlayer_ReleaseMessages();
    }
    auto size() const -> std::size_t { return outgoing_.order.size(); }
    auto messages() -> NativeMessages {
        return outgoing_.with_columns([this](auto const&... columns) -> NativeMessages {
            return {views_.column(columns)...};
        });
    }
    void clear() {
        views_.clear();
        outgoing_.with_columns([](auto&... columns) { (columns.clear(), ...); });
    }
    void send_key(MenuKey value) { append(NativeMessageKind::Key, outgoing_.keys, value); }
    void send_text(MenuText value) {
        append(NativeMessageKind::Text, outgoing_.texts, std::move(value));
    }
    void send_pointer(MenuPointer value) {
        append(NativeMessageKind::Pointer, outgoing_.pointers, value);
    }
    void present_menu(MenuPresentation const& state, std::optional<MenuUpdate> update = {}) {
        append(NativeMessageKind::Menu, outgoing_.menus, state, std::move(update));
    }
    void select_benchmark(BenchmarkAction value) {
        append(NativeMessageKind::Benchmark, outgoing_.benchmark_selections, value);
    }
    void step_viewer(ViewerStep value) {
        append(NativeMessageKind::Viewer, outgoing_.viewer_steps, value);
    }
    void present_steering(std::optional<Vector2d> value) {
        append(NativeMessageKind::Steering, outgoing_.steering, value);
    }
    void present_settings(SettingsPresentation value) {
        append(NativeMessageKind::Settings, outgoing_.settings, std::move(value));
    }
    void present_catalog(presentation::LevelCatalog value) {
        append(NativeMessageKind::Catalog, outgoing_.catalogs, std::move(value));
    }
    void present_profiles(presentation::ProfilePresentation value) {
        append(NativeMessageKind::Profiles, outgoing_.profiles, std::move(value));
    }
    void open_menu(std::string error) {
        append(NativeMessageKind::OpenMenu, outgoing_.errors, std::move(error));
    }
    void initialize_level(LevelInitialization value) {
        append(NativeMessageKind::InitializeLevel, outgoing_.initializations, value);
    }
    void present_frame(LevelPresentation value) {
        append(NativeMessageKind::Frame, outgoing_.frames, value);
    }
    void finish_level(LevelCompletion value) {
        append(NativeMessageKind::Finish, outgoing_.completions, std::move(value));
    }
    void profile_result(profiles::CreateProfileResult value) {
        append(NativeMessageKind::ProfileResult, outgoing_.profile_results, value);
    }
    void apply_settings(ApplySettings value) {
        append(NativeMessageKind::ApplySettings, outgoing_.preferences, value);
    }
    void show_error(std::string value) {
        append(NativeMessageKind::Error, outgoing_.errors, std::move(value));
    }
    void present_keyboard(KeyboardLayout const& value) {
        append(NativeMessageKind::Keyboard, outgoing_.keyboards, value);
    }
    void present_capabilities(SystemCapabilities const& value) {
        append(NativeMessageKind::Capabilities, outgoing_.capabilities, value);
    }
    void send(NativeMessageKind kind) { outgoing_.order.push_back({kind, 0}); }

  private:
    void append(NativeMessageKind kind, auto& payloads, auto&&... values) {
        auto const index{payloads.size()};
        payloads.emplace_back(std::forward<decltype(values)>(values)...);
        outgoing_.order.push_back({kind, index});
    }
    UnrealMessages incoming_{};
    NativeMessageStorage outgoing_;
    MessageViews views_;
};
}
