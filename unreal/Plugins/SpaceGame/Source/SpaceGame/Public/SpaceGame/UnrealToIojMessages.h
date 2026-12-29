#pragma once

#include <ioj/host/message_views.h>
#include <ioj/host/messages.h>
#include <ioj/index_span.h>
#include <ioj/virtual_array.h>

#include <Containers/StringView.h>
#include <UObject/ObjectPtr.h>

#include <span>
#include <string_view>
#include <utility>

class FCanvas;
class UTextureRenderTarget2D;
class UWorld;

namespace ioj {
class ALevelPresentationActor;

namespace host {
struct UnrealToIojMessages {
    void level_world_ready(ALevelPresentationActor& actor);
    void release_world(ALevelPresentationActor& actor);
    void receive(IojToUnrealMessagesView const& messages);
    void draw_overlay(UWorld const& world,
                      FCanvas& canvas,
                      TObjectPtr<UTextureRenderTarget2D>& output) const;
#if !UE_BUILD_SHIPPING
    void apply_space_dust_debug_preset(UWorld const& world, FStringView preset) const;
#endif

    void clear() noexcept {
        order_.clear();
        settings_results_.clear();
        level_results_.clear();
        viewport_results_.clear();
        characters_.clear();
    }
    auto view() const noexcept -> UnrealToIojMessagesView {
        return {order_, settings_results_, level_results_, viewport_results_, characters_};
    }

    void viewport_applied(ViewportResult value) {
        append(UnrealToIojMessageKind::ViewportApplied, viewport_results_, value);
    }
    void settings_applied(PreferenceOperation operation, std::string_view error) {
        append(UnrealToIojMessageKind::Applied,
               settings_results_,
               SettingsApplied{operation, append_text(error)});
    }
    void level_initialized(std::string_view error) {
        append(UnrealToIojMessageKind::LevelInitialized, level_results_, append_text(error));
    }
    void critical_error() { send(UnrealToIojMessageKind::CriticalError); }
    void exit_requested() { send(UnrealToIojMessageKind::ExitRequested); }

  private:
    auto has_level_in(UWorld const& world) const -> bool;
    void send(UnrealToIojMessageKind kind) { order_.push_back({.kind = kind, .index = 0}); }
    static auto synchronize_viewport(ViewportUpdate const& update) -> bool;
    void append(UnrealToIojMessageKind kind, auto& payloads, auto&& value) {
        auto const index{append_message_payload(payloads, std::forward<decltype(value)>(value))};
        order_.push_back({.kind = kind, .index = index});
    }
    auto append_text(std::string_view text) -> IndexSpan {
        auto const first{characters_.size()};
        characters_.push_back(std::span<char const>{text});
        return IndexSpan::from_half_open(first, characters_.size());
    }

    VirtualArray<UnrealToIojMessageHandle> order_;
    VirtualArray<SettingsApplied> settings_results_;
    VirtualArray<IndexSpan> level_results_;
    VirtualArray<ViewportResult> viewport_results_;
    VirtualArray<char> characters_;
    ALevelPresentationActor* level_world_{};
};
} // namespace host

SPACEGAME_API auto unreal_to_ioj_messages() -> host::UnrealToIojMessages&;
} // namespace ioj
