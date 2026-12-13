#pragma once

#include <ioj/menu/player_menu.h>

#include <chrono>
#include <optional>
#include <string>
#include <string_view>

namespace ioj::host {
struct MenuTargetView {
    auto copy() const -> MenuTarget {
        MenuTarget target{kind, std::string{id}};
        target.index = index;
        return target;
    }

    MenuTarget::Kind kind;
    unsigned index;
    std::string_view id;
};
inline auto view(MenuTarget const& target) -> MenuTargetView {
    return {target.kind, target.index, target.id};
}
struct MenuUpdateView {
    auto copy() const -> MenuUpdate { return {target.copy(), operation}; }

    MenuTargetView target;
    MenuOperation operation;
};
struct MenuPresentationView {
    auto copy() const -> MenuPresentation {
        return {
            .draft = draft,
            .screen = screen,
            .page = page,
            .focus = focus.copy(),
            .transaction = transaction,
            .device = device,
            .category = category,
            .selected_level = std::string{selected_level},
            .selected_profile_id = std::string{selected_profile_id},
            .selected_outcome = std::string{selected_outcome},
            .profile_page = profile_page,
            .display_deadline = display_deadline,
            .viewer_speed = std::string{viewer_speed},
            .benchmark_speed = std::string{benchmark_speed},
            .duration = std::string{duration},
            .presentation_mode = presentation_mode,
        };
    }

    GameSettingsEditState const& draft;
    MenuScreen screen;
    MainMenuItem page;
    MenuTargetView focus;
    SettingsTransaction transaction;
    GameSettingDevice device;
    levels::authoring::LevelCatalogCategory category;
    std::string_view selected_level;
    std::string_view selected_profile_id;
    std::string_view selected_outcome;
    ProfilePage profile_page;
    std::chrono::steady_clock::time_point display_deadline;
    std::string_view viewer_speed;
    std::string_view benchmark_speed;
    std::string_view duration;
    levels::PresentationMode presentation_mode;
};

inline auto view(MenuPresentation const& value) -> MenuPresentationView {
    return {
        .draft = value.draft,
        .screen = value.screen,
        .page = value.page,
        .focus = view(value.focus),
        .transaction = value.transaction,
        .device = value.device,
        .category = value.category,
        .selected_level = value.selected_level,
        .selected_profile_id = value.selected_profile_id,
        .selected_outcome = value.selected_outcome,
        .profile_page = value.profile_page,
        .display_deadline = value.display_deadline,
        .viewer_speed = value.viewer_speed,
        .benchmark_speed = value.benchmark_speed,
        .duration = value.duration,
        .presentation_mode = value.presentation_mode,
    };
}
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
struct MenuMessageView {
    MenuPresentationView state;
    std::optional<MenuUpdateView> update;
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
}
