#pragma once

#include <ioj/host/device_views.h>
#include <ioj/host/menu_view.h>
#include <ioj/input/presentation_events.h>
#include <ioj/menu/player_menu.h>
#include <ioj/presentation/level_catalog.h>
#include <ioj/presentation/level_frame.h>
#include <ioj/presentation/level_init.h>
#include <ioj/presentation/profile_view.h>
#include <ioj/profiles/create_profile_result.h>
#include <ioj/profiles/level_score.h>
#include <ioj/settings/player_settings_view.h>
#include <ioj/system_capabilities.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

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
struct LevelCompletionView {
    profiles::CompletedLevelView level;
    ScoreStatus score_status;
    bool show_results;
};
enum class ViewportOperation { Show, Resize, Preview, Revert, Rollback };
struct ViewportUpdate {
    ViewportOperation operation;
    int x;
    int y;
    ScreenResolution size;
};
struct ViewportResult {
    ViewportOperation operation;
    bool synchronized;
};
struct WindowActivation {
    void* window;
    unsigned message;
    std::uintptr_t wp;
    std::intptr_t lp;
};
enum class PreferenceOperation { Startup, Save, Restore };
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
struct SettingChange {
    GameSetting setting;
    GameSettingValue value; // NOLINT(ioj-no-variant)
};
struct MenuTextEditView {
    MenuControl control;
    std::string_view value;
};
enum class NativeMessageKind {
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
    std::size_t index;
};
template <typename T>
using MessageSpan = std::span<T const>;

struct NativeMessages {
    MessageSpan<NativeMessageHandle> order;
    MessageSpan<MenuKey> keys;
    MessageSpan<MenuTextView> texts;
    MessageSpan<MenuPointer> pointers;
    MessageSpan<MenuMessageView> menus;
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
enum class UnrealMessageKind {
    Hit,
    PauseInteraction,
    Action,
    Setting,
    EditText,
    SimulationMode,
    Applied,
    ViewportApplied,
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
    std::size_t index;
};
struct UnrealMessages {
    MessageSpan<UnrealMessageHandle> order;
    MessageSpan<MenuTargetView> hits;
    MessageSpan<PauseWidgetEvent> pause_events;
    MessageSpan<PlayerAction> actions;
    MessageSpan<SettingChange> settings;
    MessageSpan<MenuTextEditView> edits;
    MessageSpan<levels::LaunchMode> simulation_modes;
    MessageSpan<SettingsAppliedView> settings_results;
    MessageSpan<std::string_view> level_results;
    MessageSpan<ViewportResult> viewport_results;
};
}
