#pragma once

#include <ioj/host/message_views.h>
#include <ioj/host/messages.h>
#include <ioj/virtual_array.h>

#include <utility>

namespace ioj::host {
struct IojToUnrealMessages {
    auto view(ImDrawData* menu = nullptr) const noexcept -> IojToUnrealMessagesView {
        return {order_, initializations_, frames_, preferences_, viewports_, activations_, menu};
    }
    void clear() noexcept {
        order_.clear();
        initializations_.clear();
        frames_.clear();
        preferences_.clear();
        viewports_.clear();
        activations_.clear();
    }

    void initialize_level(LevelInitialization value) {
        append(IojToUnrealMessageKind::InitializeLevel, initializations_, value);
    }
    void present_frame(LevelPresentation value) {
        append(IojToUnrealMessageKind::Frame, frames_, value);
    }
    void finish_level() { order_.push_back({IojToUnrealMessageKind::Finish, 0}); }
    void apply_settings(ApplySettings value) {
        append(IojToUnrealMessageKind::ApplySettings, preferences_, value);
    }
    void update_viewport(ViewportUpdate value) {
        append(IojToUnrealMessageKind::Viewport, viewports_, value);
    }
    void activate_window(WindowActivation value) {
        append(IojToUnrealMessageKind::Activation, activations_, value);
    }
    void open_level() { order_.push_back({IojToUnrealMessageKind::OpenLevel, 0}); }

  private:
    void append(IojToUnrealMessageKind kind, auto& payloads, auto&&... values) {
        auto const index{
            append_message_payload(payloads, std::forward<decltype(values)>(values)...)};
        order_.push_back({kind, index});
    }

    VirtualArray<IojToUnrealMessageHandle> order_;
    VirtualArray<LevelInitialization> initializations_;
    VirtualArray<LevelPresentation> frames_;
    VirtualArray<ApplySettings> preferences_;
    VirtualArray<ViewportUpdate> viewports_;
    VirtualArray<WindowActivation> activations_;
};
}
