#pragma once

#include <ioj/host/message_views.h>
#include <ioj/host/messages.h>

#include <utility>

namespace ioj::host {
struct IojEndpoint {
    auto messages(ImDrawData* menu = nullptr) const noexcept -> IojToUnrealMessagesView {
        return make_view(outgoing_, menu);
    }
    void clear() noexcept { outgoing_.clear(); }

    void initialize_level(LevelInitialization value) {
        append(IojToUnrealMessageKind::InitializeLevel, outgoing_.initializations, value);
    }
    void present_frame(LevelPresentation value) {
        append(IojToUnrealMessageKind::Frame, outgoing_.frames, value);
    }
    void finish_level() { outgoing_.order.push_back({IojToUnrealMessageKind::Finish, 0}); }
    void apply_settings(ApplySettings value) {
        append(IojToUnrealMessageKind::ApplySettings, outgoing_.preferences, value);
    }
    void update_viewport(ViewportUpdate value) {
        append(IojToUnrealMessageKind::Viewport, outgoing_.viewports, value);
    }
    void activate_window(WindowActivation value) {
        append(IojToUnrealMessageKind::Activation, outgoing_.activations, value);
    }
    void open_level() { outgoing_.order.push_back({IojToUnrealMessageKind::OpenLevel, 0}); }

  private:
    void append(IojToUnrealMessageKind kind, auto& payloads, auto&&... values) {
        auto const index{
            append_message_payload(payloads, std::forward<decltype(values)>(values)...)};
        outgoing_.order.push_back({kind, index});
    }
    MessagesFromIojToUnreal outgoing_;
};
}
