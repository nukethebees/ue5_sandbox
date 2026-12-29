#pragma once

#include <ioj/host/message_views.h>
#include <ioj/host/messages.h>

#include <Containers/StringView.h>
#include <UObject/ObjectPtr.h>

#include <string_view>
#include <utility>

class FCanvas;
class UTextureRenderTarget2D;
class UWorld;

namespace ioj {
class ALevelPresentationActor;

namespace host {
struct UnrealEndpoint {
    void level_world_ready(ALevelPresentationActor& actor);
    void release_world(ALevelPresentationActor& actor);
    void receive(MessagesFromIojToUnrealView const& messages);
    void draw_overlay(UWorld const& world,
                      FCanvas& canvas,
                      TObjectPtr<UTextureRenderTarget2D>& output) const;
#if !UE_BUILD_SHIPPING
    void apply_space_dust_debug_preset(UWorld const& world, FStringView preset) const;
#endif

    void clear() noexcept { outgoing_.clear(); }
    auto messages() const noexcept -> MessagesFromUnrealToIojView { return make_view(outgoing_); }

    void viewport_applied(ViewportResult value) {
        append(MessageFromUnrealToIojKind::ViewportApplied, outgoing_.viewport_results, value);
    }
    void settings_applied(PreferenceOperation operation, std::string_view error) {
        append(MessageFromUnrealToIojKind::Applied,
               outgoing_.settings_results,
               SettingsApplied{operation, outgoing_.append_text(error)});
    }
    void level_initialized(std::string_view error) {
        append(MessageFromUnrealToIojKind::LevelInitialized,
               outgoing_.level_results,
               outgoing_.append_text(error));
    }
    void critical_error() { send(MessageFromUnrealToIojKind::CriticalError); }
    void exit_requested() { send(MessageFromUnrealToIojKind::ExitRequested); }

  private:
    auto has_level_in(UWorld const& world) const -> bool;
    void send(MessageFromUnrealToIojKind kind) {
        outgoing_.order.push_back({.kind = kind, .index = 0});
    }
    static auto synchronize_viewport(ViewportUpdate const& update) -> bool;
    void append(MessageFromUnrealToIojKind kind, auto& payloads, auto&& value) {
        auto const index{append_message_payload(payloads, std::forward<decltype(value)>(value))};
        outgoing_.order.push_back({.kind = kind, .index = index});
    }

    MessagesFromUnrealToIoj outgoing_;
    ALevelPresentationActor* level_world_{};
};
} // namespace host

SPACEGAME_API auto unreal_endpoint() -> host::UnrealEndpoint&;
} // namespace ioj
