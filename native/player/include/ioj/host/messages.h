#pragma once

#include <ioj/host/device_views.h>
#include <ioj/host/menu_view.h>
#include <ioj/input/presentation_events.h>
#include <ioj/levels/control_context.h>
#include <ioj/menu/player_menu.h>
#include <ioj/presentation/level_catalog.h>
#include <ioj/presentation/level_frame.h>
#include <ioj/presentation/level_init.h>
#include <ioj/presentation/profile_view.h>
#include <ioj/profiles/create_profile_result.h>
#include <ioj/profiles/level_score.h>
#include <ioj/settings/game_settings.h>
#include <ioj/settings/player_settings_view.h>
#include <ioj/system_capabilities.h>
#include <ioj/vector.h>

#include <cassert>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <utility>

namespace ioj::host {
struct MenuTextView {
    std::string_view text;
    Modifiers modifiers;
};
struct SettingsPresentationView {
    PlayerSettingsView const& values;
    std::span<ScreenResolution const> resolutions;
};
struct LevelInitialization {
    presentation::LevelInit level;
    presentation::LevelFrame frame;
};
struct LevelPresentation {
    double seconds;
    presentation::LevelFrame frame;
};
enum class ScoreStatus : std::uint8_t { Unscored, Scored, NewBest };
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-bool-member"
#endif
struct LevelCompletionView {
    profiles::CompletedLevelView level;
    ScoreStatus score_status;
    bool show_results;
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
enum class ViewportOperation : std::uint8_t { Show, Resize, Preview, Revert, Rollback };
struct ViewportUpdate {
    ViewportOperation operation;
    int x;
    int y;
    ScreenResolution size;
};
struct ObserverPickRay {
    Vector3f origin;
    Vector3f direction;
    float tolerance_per_cm{};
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
    GameSettingCategory category;
    GameSettingsState values;
};
struct SettingsAppliedView {
    PreferenceOperation operation;
    GameSettingCategory category;
    std::string_view error;
};
struct MenuTextEditView {
    MenuControl control;
    std::string_view value;
};
enum class NativeMessageKind : std::uint8_t {
    Key,
    Text,
    Pointer,
    Menu,
    OpenPause,
    ClosePause,
    Benchmark,
    Viewer,
    Steering,
    Settings,
    Catalog,
    Profiles,
    OpenMenu,
    InitializeLevel,
    Frame,
    Finish,
    ProfileResult,
    ApplySettings,
    Error,
    Keyboard,
    Capabilities,
    OpenLevel,
    Viewport,
    Activation
};
struct NativeMessageHandle {
    NativeMessageKind kind;
    std::uint16_t index;
};
template <typename T>
using MessageSpan = std::span<T const>;

struct NativeMessages {
    MessageSpan<NativeMessageHandle> order;
    MessageSpan<MenuKey> keys;
    MessageSpan<MenuTextView> texts;
    MessageSpan<MenuPointer> pointers;
    MessageSpan<MenuMessageView> menus;
    MessageSpan<levels::ControlContext> resume_contexts;
    MessageSpan<BenchmarkAction> benchmark_selections;
    MessageSpan<ViewerStep> viewer_steps;
    MessageSpan<std::optional<Vector2d>> steering;
    MessageSpan<SettingsPresentationView> settings;
    MessageSpan<presentation::LevelCatalogView> catalogs;
    MessageSpan<presentation::ProfileView> profiles;
    MessageSpan<LevelInitialization> initializations;
    MessageSpan<LevelPresentation> frames;
    MessageSpan<LevelCompletionView> completions;
    MessageSpan<profiles::CreateProfileResult> profile_results;
    MessageSpan<ApplySettings> preferences;
    MessageSpan<std::string_view> errors;
    MessageSpan<KeyboardLayoutView> keyboards;
    MessageSpan<SystemCapabilitiesView> capabilities;
    MessageSpan<ViewportUpdate> viewports;
    MessageSpan<WindowActivation> activations;
};
enum class UnrealMessageKind : std::uint8_t {
    Hit,
    PauseInteraction,
    Action,
    Setting,
    EditText,
    Applied,
    ViewportApplied,
    ObserverCameraPosition,
    ObserverPick,
    LevelInitialized,
    PausePresentationFailed,
    MainMenuReady,
    MainMenuFailed,
    LevelWorldReady,
    LevelWorldReleased,
    ExitRequested,
    CriticalError,
    RefreshCatalog,
    RefreshProfiles,
    ResetTestProfile
};
struct UnrealMessageHandle {
    UnrealMessageKind kind;
    GameSetting setting{};
    std::uint16_t index;
};
struct UnrealMessages {
    auto with_setting_value(UnrealMessageHandle handle, auto operation) const {
        assert(handle.kind == UnrealMessageKind::Setting);
        auto const index{handle.index};
        switch (game_setting_descriptor(handle.setting).value_type) {
            case GameSettingValueType::IntPoint:
                return operation(setting_resolutions[index]);
            case GameSettingValueType::GameWindowMode:
                return operation(setting_window_modes[index]);
            case GameSettingValueType::Bool:
                return operation(setting_bools[index] != 0);
            case GameSettingValueType::Float:
                return operation(setting_floats[index]);
            case GameSettingValueType::GameGraphicsPreset:
                return operation(setting_graphics_presets[index]);
            case GameSettingValueType::GameQualityLevel:
                return operation(setting_quality_levels[index]);
            case GameSettingValueType::GameAntiAliasingMethod:
                return operation(setting_aa_methods[index]);
        }
        std::unreachable();
    }

    MessageSpan<UnrealMessageHandle> order;
    MessageSpan<MenuTargetView> hits;
    MessageSpan<PauseWidgetEvent> pause_events;
    MessageSpan<PlayerAction> actions;
    MessageSpan<ScreenResolution> setting_resolutions;
    MessageSpan<GameWindowMode> setting_window_modes;
    MessageSpan<std::uint8_t> setting_bools;
    MessageSpan<float> setting_floats;
    MessageSpan<GameGraphicsPreset> setting_graphics_presets;
    MessageSpan<GameQualityLevel> setting_quality_levels;
    MessageSpan<GameAntiAliasingMethod> setting_aa_methods;
    MessageSpan<MenuTextEditView> edits;
    MessageSpan<SettingsAppliedView> settings_results;
    MessageSpan<std::string_view> level_results;
    MessageSpan<ViewportResult> viewport_results;
    MessageSpan<Vector3d> observer_camera_positions;
    MessageSpan<ObserverPickRay> observer_picks;
};
}
