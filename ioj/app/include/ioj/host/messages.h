#pragma once

#include <ioj/diagnostics.h>
#include <ioj/index_span.h>
#include <ioj/presentation/level_frame.h>
#include <ioj/presentation/level_init.h>
#include <ioj/settings/video_settings.h>
#include <ioj/try_numeric_cast.h>
#include <ioj/virtual_array.h>

#include <cstdint>
#include <span>
#include <string_view>
#include <utility>

namespace ioj::host {
inline auto append_message_payload(auto& payloads, auto&&... values) -> std::uint16_t {
    auto const index{try_numeric_cast<std::uint16_t>(payloads.size())};
    if (!index) {
        fatal_error("Cannot enqueue message: payload column exceeds the 16-bit index range");
    }

    payloads.emplace_back(std::forward<decltype(values)>(values)...);
    return *index;
}

struct LevelInitialization {
    presentation::LevelInit level;
    presentation::LevelFrame frame;
};
struct LevelPresentation {
    double seconds;
    presentation::LevelFrame frame;
};
enum class ViewportOperation : std::uint8_t { Show, Resize };
struct ViewportUpdate {
    ViewportOperation operation;
    int x;
    int y;
    ScreenResolution size;
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-bool-member"
#endif
struct ViewportResult {
    bool synchronized;
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
struct WindowActivation {
    void* window;
    unsigned message;
    std::uintptr_t wp;
    std::intptr_t lp;
};
enum class PreferenceOperation : std::uint8_t { Startup, Save, Restore };
struct ApplySettings {
    PreferenceOperation operation;
    VideoSettings values;
};
struct SettingsApplied {
    PreferenceOperation operation;
    IndexSpan error;
};
enum class MessageFromIojToUnrealKind : std::uint8_t {
    InitializeLevel,
    Frame,
    Finish,
    ApplySettings,
    OpenLevel,
    Viewport,
    Activation
};
struct MessageFromIojToUnrealHandle {
    MessageFromIojToUnrealKind kind;
    std::uint16_t index;
};
enum class MessageFromUnrealToIojKind : std::uint8_t {
    Applied,
    ViewportApplied,
    LevelInitialized,
    LevelWorldReady,
    LevelWorldReleased,
    ExitRequested,
    CriticalError
};
struct MessageFromUnrealToIojHandle {
    MessageFromUnrealToIojKind kind;
    std::uint16_t index;
};

struct MessagesFromIojToUnreal {
    void clear() noexcept {
        order.clear();
        initializations.clear();
        frames.clear();
        preferences.clear();
        viewports.clear();
        activations.clear();
    }

    VirtualArray<MessageFromIojToUnrealHandle> order;
    VirtualArray<LevelInitialization> initializations;
    VirtualArray<LevelPresentation> frames;
    VirtualArray<ApplySettings> preferences;
    VirtualArray<ViewportUpdate> viewports;
    VirtualArray<WindowActivation> activations;
};

struct MessagesFromUnrealToIoj {
    void clear() noexcept {
        order.clear();
        settings_results.clear();
        level_results.clear();
        viewport_results.clear();
        characters.clear();
    }

    auto append_text(std::string_view text) -> IndexSpan {
        auto const first{characters.size()};
        characters.push_back(std::span<char const>{text});
        return IndexSpan::from_half_open(first, characters.size());
    }

    VirtualArray<MessageFromUnrealToIojHandle> order;
    VirtualArray<SettingsApplied> settings_results;
    VirtualArray<IndexSpan> level_results;
    VirtualArray<ViewportResult> viewport_results;
    VirtualArray<char> characters;
};
}
