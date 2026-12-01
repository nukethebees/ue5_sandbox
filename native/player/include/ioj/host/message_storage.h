#pragma once

#include <ioj/host/messages.h>

#include <optional>
#include <string>
#include <vector>

namespace ioj::host {
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
struct MenuMessage {
    MenuPresentation state;
    std::optional<MenuUpdate> update;
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
struct SettingsPresentation {
    PlayerSettingsView values;
    std::vector<ScreenResolution> resolutions;
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-bool-member"
#endif
struct LevelCompletion {
    profiles::CompletedLevel level;
    bool new_best;
    bool show_results;
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
struct SettingsApplied {
    PreferenceOperation operation;
    GameSettingCategory category;
    std::string error;
};
struct MenuTextEdit {
    MenuControl control;
    std::string value;
};

struct NativeMessageStorage {
    auto with_columns(this auto& self, auto operation) {
        return operation(self.order,
                         self.keys,
                         self.texts,
                         self.pointers,
                         self.menus,
                         self.benchmark_selections,
                         self.viewer_steps,
                         self.steering,
                         self.settings,
                         self.catalogs,
                         self.profiles,
                         self.initializations,
                         self.frames,
                         self.completions,
                         self.profile_results,
                         self.preferences,
                         self.errors,
                         self.keyboards,
                         self.capabilities,
                         self.viewports,
                         self.activations);
    }

    std::vector<NativeMessageHandle> order;
    std::vector<MenuKey> keys;
    std::vector<MenuText> texts;
    std::vector<MenuPointer> pointers;
    std::vector<MenuMessage> menus;
    std::vector<BenchmarkAction> benchmark_selections;
    std::vector<ViewerStep> viewer_steps;
    std::vector<std::optional<Vector2d>> steering;
    std::vector<SettingsPresentation> settings;
    std::vector<presentation::LevelCatalog> catalogs;
    std::vector<presentation::ProfilePresentation> profiles;
    std::vector<LevelInitialization> initializations;
    std::vector<LevelPresentation> frames;
    std::vector<LevelCompletion> completions;
    std::vector<profiles::CreateProfileResult> profile_results;
    std::vector<ApplySettings> preferences;
    std::vector<std::string> errors;
    std::vector<KeyboardLayout> keyboards;
    std::vector<SystemCapabilities> capabilities;
    std::vector<ViewportUpdate> viewports;
    std::vector<WindowActivation> activations;
};

struct UnrealMessageStorage {
    auto with_columns(this auto& self, auto operation) {
        return operation(self.order,
                         self.hits,
                         self.pause_events,
                         self.actions,
                         self.settings,
                         self.edits,
                         self.simulation_modes,
                         self.settings_results,
                         self.level_results,
                         self.viewport_results);
    }

    std::vector<UnrealMessageHandle> order;
    std::vector<MenuTarget> hits;
    std::vector<PauseWidgetEvent> pause_events;
    std::vector<PlayerAction> actions;
    std::vector<SettingChange> settings;
    std::vector<MenuTextEdit> edits;
    std::vector<levels::LaunchMode> simulation_modes;
    std::vector<SettingsApplied> settings_results;
    std::vector<std::string> level_results;
    std::vector<ViewportResult> viewport_results;
};
}
