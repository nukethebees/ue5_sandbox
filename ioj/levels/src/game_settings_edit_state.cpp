#include <ioj/settings/game_settings_edit_state.h>

#include <ioj/enum_traits.h>
#include <ioj/input/logical/flight_controls.h>
#include <ioj/members.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <concepts>
#include <format>
#include <string>
#include <utility>
#include <vector>

namespace ioj {
namespace {
auto setting_values_equal(GameSetting setting,
                          GameSettingsState const& left,
                          GameSettingsState const& right) -> bool {
    return visit_game_setting(
        setting,
        [](auto a, auto b) {
            if constexpr (std::same_as<decltype(a), float>) {
                return a == b || (std::isnan(a) && std::isnan(b));
            } else {
                return a == b;
            }
        },
        left,
        right);
}
}

auto graphics_preset(GameSettingsState const& state) -> GameGraphicsPreset {
    auto const& video{state.video};
    auto const quality{video.view_distance_quality};
    if (!members_equal(quality, video)) {
        return GameGraphicsPreset::Custom;
    }

    return static_cast<GameGraphicsPreset>(static_cast<std::uint8_t>(quality) + 1);
}

auto game_setting_is_available(GameSettingAvailabilityProvider const provider,
                               GameSettingsState const& state) -> bool {
    return provider != GameSettingAvailabilityProvider::AAQuality ||
           state.video.aa_method != GameAntiAliasingMethod::Off;
}

auto resolution_choices(std::span<ScreenResolution const> resolutions)
    -> std::vector<GameSettingChoice<ScreenResolution>> {
    std::vector<ScreenResolution> sorted{resolutions.begin(), resolutions.end()};
    std::erase_if(sorted, [](auto const value) { return value.width <= 0 || value.height <= 0; });
    std::ranges::sort(sorted, [](auto const left, auto const right) {
        return left.width == right.width ? left.height < right.height : left.width < right.width;
    });
    auto const duplicates{std::ranges::unique(sorted)};
    sorted.erase(duplicates.begin(), duplicates.end());
    std::vector<GameSettingChoice<ScreenResolution>> result;
    result.reserve(sorted.size());
    for (auto const resolution : sorted) {
        result.push_back({resolution, std::format("{} x {}", resolution.width, resolution.height)});
    }

    return result;
}

auto frame_rate_choices() -> std::vector<GameSettingChoice<float>> {
    std::vector<GameSettingChoice<float>> result{{0.f, "Uncapped"}};
    for (auto const limit : {30, 60, 90, 120, 144, 165, 240}) {
        result.push_back({static_cast<float>(limit), std::format("{}", limit)});
    }

    return result;
}

void GameSettingsEditState::apply_graphics_preset(GameGraphicsPreset preset) {
    if (preset == GameGraphicsPreset::Custom) {
        return;
    }

    auto const quality{static_cast<GameQualityLevel>(static_cast<std::uint8_t>(preset) - 1)};
    pending_.video.overall_quality = preset;
    assign_members(quality, pending_.video);
}

auto GameSettingsEditState::has_display_edits() const -> bool {
    return pending_.video.window_mode != applied_.video.window_mode ||
           pending_.video.resolution != applied_.video.resolution;
}

void GameSettingsEditState::set_running_display(WindowDisplaySettings display) {
    if (!has_display_edits()) {
        pending_.video.window_mode = display.mode;
        pending_.video.resolution = display.resolution;
    }
    applied_.video.window_mode = display.mode;
    applied_.video.resolution = display.resolution;
}

void GameSettingsEditState::begin(GameSettingsState applied, GameSettingsState defaults) {
    binding_edit_ = {};
    applied.video.overall_quality = graphics_preset(applied);
    defaults.video.overall_quality = graphics_preset(defaults);
    applied_ = applied;
    pending_ = applied_;
    defaults_ = defaults;
}

void GameSettingsEditState::cancel() {
    binding_edit_ = {};
    pending_ = applied_;
}

auto GameSettingsEditState::binding_conflicts(FlightMapping mapping, PhysicalKey key) const
    -> std::vector<FlightMapping> {
    std::vector<FlightMapping> conflicts;
    if (key == PhysicalKey::Unbound) {
        return conflicts;
    }
    for (auto other : EnumTraits<FlightMapping>::values) {
        if (other != mapping && is_gamepad_mapping(other) == is_gamepad_mapping(mapping) &&
            pending_.controls.bindings[other] == key) {
            conflicts.push_back(other);
        }
    }
    return conflicts;
}

auto GameSettingsEditState::set_binding(FlightMapping mapping,
                                        PhysicalKey key,
                                        bool replace_conflicts) -> bool {
    if (key != PhysicalKey::Unbound && !accepts_binding(mapping, key)) {
        return false;
    }
    auto const conflicts{binding_conflicts(mapping, key)};
    if (!conflicts.empty() && !replace_conflicts) {
        return false;
    }
    for (auto other : conflicts) {
        pending_.controls.bindings[other] = PhysicalKey::Unbound;
    }
    pending_.controls.bindings[mapping] = key;
    return true;
}

void GameSettingsEditState::reset_category(GameSettingCategory const category) {
    if (category == GameSettingCategory::Controls) {
        pending_.controls.bindings = defaults_.controls.bindings;
    }

    for (auto const& descriptor : game_setting_descriptors()) {
        if (descriptor.category == category) {
            visit_game_setting(
                descriptor.id,
                [&](auto value) { set_game_setting_value(pending_, descriptor.id, value); },
                defaults_);
        }
    }
}

void GameSettingsEditState::manage_binding(FlightMapping mapping) {
    binding_edit_ = {.mapping = mapping, .prompt = BindingPrompt::Manage};
}

auto GameSettingsEditState::binding_action_available(BindingChoice choice) const -> bool {
    auto const mapping{binding_edit_.mapping};
    switch (choice) {
        case BindingChoice::Change:
            return binding_edit_.prompt == BindingPrompt::Manage;
        case BindingChoice::Clear:
            return binding_edit_.prompt == BindingPrompt::Manage &&
                   pending_.controls.bindings[mapping] != PhysicalKey::Unbound;
        case BindingChoice::Reset:
            return binding_edit_.prompt == BindingPrompt::Manage &&
                   pending_.controls.bindings[mapping] != defaults_.controls.bindings[mapping];
        case BindingChoice::Replace:
            return binding_edit_.prompt == BindingPrompt::Conflict;
        case BindingChoice::Cancel:
            return binding_edit_.prompt != BindingPrompt::Closed;
    }
    std::unreachable();
}

void GameSettingsEditState::choose_binding_action(BindingChoice choice) {
    if (!binding_action_available(choice)) {
        return;
    }

    switch (choice) {
        case BindingChoice::Change:
            binding_edit_.prompt = BindingPrompt::Capture;
            return;
        case BindingChoice::Reset:
            propose_binding(defaults_.controls.bindings[binding_edit_.mapping]);
            return;
        case BindingChoice::Clear:
            propose_binding(PhysicalKey::Unbound);
            return;
        case BindingChoice::Replace:
            set_binding(binding_edit_.mapping, binding_edit_.candidate, true);
            break;
        case BindingChoice::Cancel:
            break;
    }
    binding_edit_.prompt = BindingPrompt::Closed;
}

void GameSettingsEditState::capture_binding(PhysicalKey key) {
    if (key == PhysicalKey::Escape || key == PhysicalKey::GamepadFaceButtonRight) {
        choose_binding_action(BindingChoice::Cancel);
    } else {
        propose_binding(key);
    }
}

void GameSettingsEditState::propose_binding(PhysicalKey key) {
    auto& edit{binding_edit_};
    edit.candidate = key;
    if (key != PhysicalKey::Unbound && !accepts_binding(edit.mapping, key)) {
        edit.prompt = BindingPrompt::Unsupported;
        return;
    }
    if (!binding_conflicts(edit.mapping, key).empty()) {
        edit.prompt = BindingPrompt::Conflict;
        edit.selected = BindingChoice::Replace;
        return;
    }
    set_binding(edit.mapping, key, false);
    edit.prompt = BindingPrompt::Closed;
}

void GameSettingsEditState::navigate_binding(MenuCommand command) {
    if (command == MenuCommand::Accept || command == MenuCommand::Back) {
        choose_binding_action(command == MenuCommand::Back ? BindingChoice::Cancel
                                                           : binding_edit_.selected);
        return;
    }
    constexpr std::array choices{BindingChoice::Change,
                                 BindingChoice::Clear,
                                 BindingChoice::Reset,
                                 BindingChoice::Replace,
                                 BindingChoice::Cancel};
    auto index{static_cast<std::size_t>(binding_edit_.selected)};
    auto const backward{command == MenuCommand::Up || command == MenuCommand::Left ||
                        command == MenuCommand::Previous};
    do {
        index = (index + (backward ? choices.size() - 1 : 1)) % choices.size();
    } while (!binding_action_available(choices[index]));
    binding_edit_.selected = choices[index];
}

auto GameSettingsEditState::applied() const -> GameSettingsState const& {
    return applied_;
}

auto GameSettingsEditState::pending() const -> GameSettingsState const& {
    return pending_;
}

auto GameSettingsEditState::is_dirty() const -> bool {
    if (pending_.controls.bindings != applied_.controls.bindings) {
        return true;
    }

    for (auto const& descriptor : game_setting_descriptors()) {
        if (!setting_values_equal(descriptor.id, pending_, applied_)) {
            return true;
        }
    }

    return false;
}

auto GameSettingsEditState::is_dirty(GameSettingCategory const category) const -> bool {
    if (category == GameSettingCategory::Controls &&
        pending_.controls.bindings != applied_.controls.bindings) {
        return true;
    }

    for (auto const& descriptor : game_setting_descriptors()) {
        if (descriptor.category == category &&
            !setting_values_equal(descriptor.id, pending_, applied_)) {
            return true;
        }
    }

    return false;
}

auto GameSettingsEditState::is_at_defaults(GameSettingCategory const category) const -> bool {
    if (category == GameSettingCategory::Controls &&
        pending_.controls.bindings != defaults_.controls.bindings) {
        return false;
    }

    for (auto const& descriptor : game_setting_descriptors()) {
        if (descriptor.category == category &&
            !setting_values_equal(descriptor.id, pending_, defaults_)) {
            return false;
        }
    }

    return true;
}

} // namespace ioj
