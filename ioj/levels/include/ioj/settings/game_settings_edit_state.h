#pragma once

#include <ioj/input/logical/actions.h>
#include <ioj/settings/game_setting_choice.h>
#include <ioj/settings/game_setting_value_type.h>
#include <ioj/settings/game_settings.h>
#include <ioj/settings/window_display_settings.h>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <concepts>
#include <cstdint>
#include <optional>
#include <type_traits>
#include <utility>
#include <vector>

namespace ioj {

auto graphics_preset(GameSettingsState const& state) -> GameGraphicsPreset;
auto game_setting_is_available(GameSettingAvailabilityProvider provider,
                               GameSettingsState const& state) -> bool;

template <typename T>
auto normalize_game_setting_value(GameSettingDescriptor const& descriptor, T value)
    -> std::optional<T> {
    if (descriptor.value_type != game_setting_value_type(std::type_identity<T>{})) {
        return {};
    }

    if constexpr (std::same_as<T, float>) {
        if (!std::isfinite(value)) {
            return {};
        }
        if (descriptor.control_kind == SettingControlKind::FloatRange) {
            return std::clamp(value,
                              static_cast<float>(descriptor.minimum),
                              static_cast<float>(descriptor.maximum));
        }
    }

    if constexpr (!std::same_as<T, bool> && !std::same_as<T, ScreenResolution>) {
        if (descriptor.control_kind == SettingControlKind::Choice &&
            descriptor.options_provider != GameSettingOptionProvider::None) {
            auto const choices{game_setting_choices<T>(descriptor.options_provider)};
            if (!std::ranges::contains(choices, value, &GameSettingChoice<T>::value)) {
                return {};
            }
        }
    }
    return value;
}

enum class BindingPrompt : std::uint8_t { Closed, Manage, Capture, Unsupported, Conflict };

enum class BindingChoice : std::uint8_t { Change, Clear, Reset, Replace, Cancel };

struct BindingEdit {
    FlightMapping mapping{};
    PhysicalKey candidate{};
    BindingPrompt prompt{};
    BindingChoice selected{};
};

class GameSettingsEditState {
  public:
    void begin(GameSettingsState applied, GameSettingsState defaults);
    auto has_display_edits() const -> bool;
    void set_running_display(WindowDisplaySettings display);
    void cancel();
    template <typename T>
    auto set_setting(GameSetting setting, T value) -> bool {
        auto const normalized{
            normalize_game_setting_value(game_setting_descriptor(setting), value)};
        if (!normalized) {
            return false;
        }

        if constexpr (std::same_as<T, GameGraphicsPreset>) {
            apply_graphics_preset(*normalized);
        } else {
            set_game_setting_value(pending_, setting, *normalized);
            if constexpr (std::same_as<T, GameQualityLevel>) {
                pending_.video.overall_quality = graphics_preset(pending_);
            }
        }
        return true;
    }
    auto binding_conflicts(FlightMapping mapping, PhysicalKey key) const
        -> std::vector<FlightMapping>;
    auto set_binding(FlightMapping mapping, PhysicalKey key, bool replace_conflicts) -> bool;
    void manage_binding(FlightMapping mapping);
    void choose_binding_action(BindingChoice choice);
    void capture_binding(PhysicalKey key);
    void navigate_binding(MenuCommand command);
    auto binding_edit() const -> BindingEdit const& { return binding_edit_; }
    auto binding_action_available(BindingChoice choice) const -> bool;
    void reset_category(GameSettingCategory category);

    auto applied() const -> GameSettingsState const&;
    auto pending() const -> GameSettingsState const&;
    template <typename T>
    auto value(GameSetting setting) const -> T {
        return visit_game_setting(
            setting,
            [](auto field) -> T {
                if constexpr (std::same_as<decltype(field), T>) {
                    return field;
                } else {
                    assert(false && "Incorrect setting field type");
                    std::unreachable();
                }
            },
            pending_);
    }
    auto is_dirty() const -> bool;
    auto is_dirty(GameSettingCategory category) const -> bool;
    auto is_at_defaults(GameSettingCategory category) const -> bool;
  private:
    void apply_graphics_preset(GameGraphicsPreset preset);
    void propose_binding(PhysicalKey key);

    BindingEdit binding_edit_;
    GameSettingsState applied_{};
    GameSettingsState pending_{};
    GameSettingsState defaults_{};
};

} // namespace ioj
