#pragma once

#include <ioj/presentation/level_frame.h>
#include <ioj/presentation/level_init.h>
#include <ioj/settings/video_settings.h>

#include <cstdint>
#include <span>
#include <string_view>

struct ImDrawData;

namespace ioj::host {
struct LevelInitialization {
    presentation::LevelInit level;
    presentation::LevelFrame frame;
};
struct LevelPresentation {
    double seconds;
    presentation::LevelFrame frame;
};
enum class ViewportOperation : std::uint8_t { Show, Resize, Preview, Revert, Rollback };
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
    ViewportOperation operation;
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
struct SettingsAppliedView {
    PreferenceOperation operation;
    std::string_view error;
};
enum class NativeMessageKind : std::uint8_t {
    InitializeLevel,
    Frame,
    Finish,
    ApplySettings,
    OpenLevel,
    Viewport,
    Activation
};
struct NativeMessageHandle {
    NativeMessageKind kind;
    std::uint16_t index;
};
struct NativeMessages {
    std::span<NativeMessageHandle const> order;
    std::span<LevelInitialization const> initializations;
    std::span<LevelPresentation const> frames;
    std::span<ApplySettings const> preferences;
    std::span<ViewportUpdate const> viewports;
    std::span<WindowActivation const> activations;
    // Borrowed from the native ImGui context for this host tick only.
    ImDrawData* menu{};
};
enum class UnrealMessageKind : std::uint8_t {
    Applied,
    ViewportApplied,
    LevelInitialized,
    LevelWorldReady,
    LevelWorldReleased,
    ExitRequested,
    CriticalError
};
struct UnrealMessageHandle {
    UnrealMessageKind kind;
    std::uint16_t index;
};
struct UnrealMessages {
    std::span<UnrealMessageHandle const> order;
    std::span<SettingsAppliedView const> settings_results;
    std::span<std::string_view const> level_results;
    std::span<ViewportResult const> viewport_results;
};
}
