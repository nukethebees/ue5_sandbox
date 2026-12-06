#pragma once

#include <ioj/diagnostics.h>
#include <ioj/host/messages.h>
#include <ioj/levels/control_context.h>
#include <ioj/try_numeric_cast.h>

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace ioj::host {
inline auto append_message_payload(auto& payloads, auto&&... values) -> std::uint16_t {
    auto const index{try_numeric_cast<std::uint16_t>(payloads.size())};
    if (!index) {
        fatal_error("Cannot enqueue message: payload vector exceeds the 16-bit index range");
    }

    payloads.emplace_back(std::forward<decltype(values)>(values)...);
    return *index;
}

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
                         self.resume_contexts,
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
    std::vector<levels::ControlContext> resume_contexts;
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
    auto setting_values(ScreenResolution) -> auto& { return setting_resolutions; }
    auto setting_values(GameWindowMode) -> auto& { return setting_window_modes; }
    auto setting_values(bool) -> auto& { return setting_bools; }
    auto setting_values(float) -> auto& { return setting_floats; }
    auto setting_values(GameGraphicsPreset) -> auto& { return setting_graphics_presets; }
    auto setting_values(GameQualityLevel) -> auto& { return setting_quality_levels; }
    auto setting_values(GameAntiAliasingMethod) -> auto& { return setting_aa_methods; }

    auto with_columns(this auto& self, auto operation) {
        return operation(self.order,
                         self.hits,
                         self.pause_events,
                         self.actions,
                         self.setting_resolutions,
                         self.setting_window_modes,
                         self.setting_bools,
                         self.setting_floats,
                         self.setting_graphics_presets,
                         self.setting_quality_levels,
                         self.setting_aa_methods,
                         self.edits,
                         self.settings_results,
                         self.level_results,
                         self.viewport_results,
                         self.observer_camera_positions,
                         self.observer_picks);
    }

    std::vector<UnrealMessageHandle> order;
    std::vector<MenuTarget> hits;
    std::vector<PauseWidgetEvent> pause_events;
    std::vector<PlayerAction> actions;
    std::vector<ScreenResolution> setting_resolutions;
    std::vector<GameWindowMode> setting_window_modes;
    std::vector<std::uint8_t> setting_bools;
    std::vector<float> setting_floats;
    std::vector<GameGraphicsPreset> setting_graphics_presets;
    std::vector<GameQualityLevel> setting_quality_levels;
    std::vector<GameAntiAliasingMethod> setting_aa_methods;
    std::vector<MenuTextEdit> edits;
    std::vector<SettingsApplied> settings_results;
    std::vector<std::string> level_results;
    std::vector<ViewportResult> viewport_results;
    std::vector<Vector3d> observer_camera_positions;
    std::vector<ObserverPickRay> observer_picks;
};
}
