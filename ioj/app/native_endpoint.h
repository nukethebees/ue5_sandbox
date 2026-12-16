#pragma once

#include <ioj/host/message_storage.h>
#include <ioj/host/messages.h>

#include <memory_resource>
#include <utility>
#include <vector>

namespace ioj::host {
struct NativeEndpoint {
    explicit NativeEndpoint(std::pmr::memory_resource& memory = *std::pmr::get_default_resource())
        : outgoing_{memory} {}
    auto messages(ImDrawData* menu = nullptr) -> NativeMessages {
        return outgoing_.with_columns(
            [menu](auto const&... columns) -> NativeMessages { return {columns..., menu}; });
    }
    void clear() {
        outgoing_.with_columns([](auto&... columns) { (columns.clear(), ...); });
    }
    void initialize_level(LevelInitialization value) {
        append(NativeMessageKind::InitializeLevel, outgoing_.initializations, value);
    }
    void present_frame(LevelPresentation value) {
        append(NativeMessageKind::Frame, outgoing_.frames, value);
    }
    void finish_level() { outgoing_.order.push_back({NativeMessageKind::Finish, 0}); }
    void apply_settings(ApplySettings value) {
        append(NativeMessageKind::ApplySettings, outgoing_.preferences, value);
    }
    void update_viewport(ViewportUpdate value) {
        append(NativeMessageKind::Viewport, outgoing_.viewports, value);
    }
    void activate_window(WindowActivation value) {
        append(NativeMessageKind::Activation, outgoing_.activations, value);
    }
    void open_level() { outgoing_.order.push_back({NativeMessageKind::OpenLevel, 0}); }

  private:
    void append(NativeMessageKind kind, auto& payloads, auto&&... values) {
        auto const index{
            append_message_payload(payloads, std::forward<decltype(values)>(values)...)};
        outgoing_.order.push_back({kind, index});
    }
    NativeMessageStorage outgoing_;
};
}
