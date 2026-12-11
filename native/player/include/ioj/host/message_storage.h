#pragma once

#include <ioj/diagnostics.h>
#include <ioj/host/messages.h>
#include <ioj/levels/control_context.h>
#include <ioj/try_numeric_cast.h>

#include <cstdint>
#include <memory_resource>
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
    explicit NativeMessageStorage(std::pmr::memory_resource& memory)
        : order{&memory}
        , keys{&memory}
        , texts{&memory}
        , pointers{&memory}
        , menus{&memory}
        , resume_contexts{&memory}
        , benchmark_selections{&memory}
        , viewer_steps{&memory}
        , steering{&memory}
        , settings{&memory}
        , catalogs{&memory}
        , profiles{&memory}
        , initializations{&memory}
        , frames{&memory}
        , completions{&memory}
        , profile_results{&memory}
        , preferences{&memory}
        , errors{&memory}
        , keyboards{&memory}
        , capabilities{&memory}
        , viewports{&memory}
        , activations{&memory} {}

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

    std::pmr::vector<NativeMessageHandle> order;
    std::pmr::vector<MenuKey> keys;
    std::pmr::vector<MenuText> texts;
    std::pmr::vector<MenuPointer> pointers;
    std::pmr::vector<MenuMessage> menus;
    std::pmr::vector<levels::ControlContext> resume_contexts;
    std::pmr::vector<BenchmarkAction> benchmark_selections;
    std::pmr::vector<ViewerStep> viewer_steps;
    std::pmr::vector<std::optional<Vector2d>> steering;
    std::pmr::vector<SettingsPresentation> settings;
    std::pmr::vector<presentation::LevelCatalog> catalogs;
    std::pmr::vector<presentation::ProfilePresentation> profiles;
    std::pmr::vector<LevelInitialization> initializations;
    std::pmr::vector<LevelPresentation> frames;
    std::pmr::vector<LevelCompletion> completions;
    std::pmr::vector<profiles::CreateProfileResult> profile_results;
    std::pmr::vector<ApplySettings> preferences;
    std::pmr::vector<std::string> errors;
    std::pmr::vector<KeyboardLayout> keyboards;
    std::pmr::vector<SystemCapabilities> capabilities;
    std::pmr::vector<ViewportUpdate> viewports;
    std::pmr::vector<WindowActivation> activations;
};

struct UnrealMessageStorage {
    explicit UnrealMessageStorage(std::pmr::memory_resource& memory)
        : order{&memory}
        , hits{&memory}
        , pause_events{&memory}
        , actions{&memory}
        , setting_resolutions{&memory}
        , setting_window_modes{&memory}
        , setting_bools{&memory}
        , setting_floats{&memory}
        , setting_graphics_presets{&memory}
        , setting_quality_levels{&memory}
        , setting_aa_methods{&memory}
        , edits{&memory}
        , settings_results{&memory}
        , level_results{&memory}
        , viewport_results{&memory}
        , observer_camera_positions{&memory}
        , observer_picks{&memory} {}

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

    std::pmr::vector<UnrealMessageHandle> order;
    std::pmr::vector<MenuTarget> hits;
    std::pmr::vector<PauseWidgetEvent> pause_events;
    std::pmr::vector<PlayerAction> actions;
    std::pmr::vector<ScreenResolution> setting_resolutions;
    std::pmr::vector<GameWindowMode> setting_window_modes;
    std::pmr::vector<std::uint8_t> setting_bools;
    std::pmr::vector<float> setting_floats;
    std::pmr::vector<GameGraphicsPreset> setting_graphics_presets;
    std::pmr::vector<GameQualityLevel> setting_quality_levels;
    std::pmr::vector<GameAntiAliasingMethod> setting_aa_methods;
    std::pmr::vector<MenuTextEdit> edits;
    std::pmr::vector<SettingsApplied> settings_results;
    std::pmr::vector<std::string> level_results;
    std::pmr::vector<ViewportResult> viewport_results;
    std::pmr::vector<Vector3d> observer_camera_positions;
    std::pmr::vector<ObserverPickRay> observer_picks;
};
}
