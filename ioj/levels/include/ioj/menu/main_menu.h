#pragma once

#include <ioj/duration.h>
#include <ioj/frame_array.h>
#include <ioj/input/input_actions.h>
#include <ioj/input/logical/actions.h>
#include <ioj/input/logical/flight_controls.h>
#include <ioj/input/physical/physical_key.h>
#include <ioj/levels/launch_options.h>
#include <ioj/levels/level_catalog_category.h>
#include <ioj/settings/game_settings_edit_state.h>
#include <ioj/settings/player_settings_view.h>
#include <ioj/virtual_array.h>

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <utility>

namespace ioj {
enum class MenuScreen : std::uint8_t { Main, Pause, Completion, Closed };
enum class MenuOperation : std::uint8_t { Focus, Activate, RefreshSettings, BindingPrompt };

struct MenuTarget {
    enum class Kind : std::uint8_t {
        Page,
        PauseItem,
        Device,
        Setting,
        Mapping,
        Binding,
        Category,
        Control,
        Level
    };

    MenuTarget(host::PauseMenuItem item)
        : kind{Kind::PauseItem}
        , index{static_cast<unsigned>(item)} {}
    auto pause_item() const -> host::PauseMenuItem {
        return static_cast<host::PauseMenuItem>(index);
    }
    MenuTarget(MainMenuItem value)
        : kind{Kind::Page}
        , index{static_cast<unsigned>(value)} {}
    MenuTarget(GameSettingDevice value)
        : kind{Kind::Device}
        , index{static_cast<unsigned>(value)} {}
    MenuTarget(GameSetting value)
        : kind{Kind::Setting}
        , index{static_cast<unsigned>(value)} {}
    MenuTarget(FlightMapping value)
        : kind{Kind::Mapping}
        , index{static_cast<unsigned>(value)} {}
    MenuTarget(BindingChoice value)
        : kind{Kind::Binding}
        , index{static_cast<unsigned>(value)} {}
    MenuTarget(levels::authoring::LevelCatalogCategory value)
        : kind{Kind::Category}
        , index{static_cast<unsigned>(value)} {}
    MenuTarget(MenuControl value)
        : kind{Kind::Control}
        , index{static_cast<unsigned>(value)} {}
    explicit MenuTarget(std::string level_id)
        : kind{Kind::Level}
        , id{std::move(level_id)} {}
    auto operator==(MenuTarget const&) const -> bool = default;
    auto page() const -> MainMenuItem { return static_cast<MainMenuItem>(index); }
    auto device() const -> GameSettingDevice { return static_cast<GameSettingDevice>(index); }
    auto setting() const -> GameSetting { return static_cast<GameSetting>(index); }
    auto mapping() const -> FlightMapping { return static_cast<FlightMapping>(index); }
    auto binding() const -> BindingChoice { return static_cast<BindingChoice>(index); }
    auto category() const -> levels::authoring::LevelCatalogCategory {
        return static_cast<levels::authoring::LevelCatalogCategory>(index);
    }
    auto control() const -> MenuControl { return static_cast<MenuControl>(index); }

    Kind kind;
    unsigned index{};
    std::string id;
};

struct MenuUpdate {
    MenuTarget target;
    MenuOperation operation;
};

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-bool-member"
#endif
struct CatalogControl {
    std::string id;
    levels::authoring::LevelCatalogCategory category;
    bool available;

    auto visible_in(levels::authoring::LevelCatalogCategory tab) const -> bool {
        return category == tab;
    }
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

class MainMenu {
  public:
    auto screen() const -> MenuScreen { return screen_; }
    auto page() const -> MainMenuItem { return page_; }
    auto focus() const -> MenuTarget const& { return focus_; }
    auto selected_level() const -> std::string const& { return selected_level_; }
    auto navigation_blocked() const -> bool;
    auto launch_options(Duration& duration) const -> std::optional<levels::LaunchOptions>;

    auto settings_draft() -> GameSettingsEditState& { return draft_; }
    void remember_level(std::string id) { selected_level_ = std::move(id); }
    void clear_catalog() { levels_.clear(); }
    void replace_catalog(VirtualArray<CatalogControl> entries, PlayerSettingsView const& settings);

    auto pause_item() const -> host::PauseMenuItem;
    auto select_pause_item(host::PauseMenuItem item) -> bool;
    auto navigate_pause(MenuCommand command) -> std::optional<host::PauseMenuItem>;
    void open(MenuScreen next, bool content = false);
    void select_page(MainMenuItem item);
    auto navigate(MenuCommand command, PlayerSettingsView const& settings)
        -> std::optional<MenuUpdate>;
    auto edit_text(MenuControl control, std::string text) -> std::optional<MenuUpdate>;
    auto activate(MenuTarget target, PlayerSettingsView const& settings)
        -> std::optional<MenuUpdate>;
    auto content_targets(PlayerSettingsView const& settings, FrameArray<MenuTarget>& storage) const
        -> std::span<MenuTarget>;
    auto primary_target(PlayerSettingsView const& settings) const -> MenuTarget;
    auto select(MenuTarget target) -> MenuUpdate;

    auto input_mode() const -> MenuInputMode {
        auto const prompt{draft_.binding_edit().prompt};
        if (prompt == BindingPrompt::Capture || prompt == BindingPrompt::Unsupported) {
            return MenuInputMode::BindingCapture;
        }
        if (focus_.kind == MenuTarget::Kind::Control && is_text_entry(focus_.control())) {
            return MenuInputMode::TextEntry;
        }
        return MenuInputMode::Navigation;
    }

  private:
    auto speed_value() const -> std::optional<double>;
    auto duration_value() const -> std::optional<double>;
    auto accepts_input() const -> bool { return screen_ != MenuScreen::Closed; }

    GameSettingsEditState draft_;
    MenuScreen screen_{MenuScreen::Main};
    MainMenuItem page_{MainMenuItem::SelectLevel};
    MenuTarget focus_{MainMenuItem::SelectLevel};
    GameSettingDevice device_{GameSettingDevice::KeyboardMouse};
    levels::authoring::LevelCatalogCategory category_{};
    std::string selected_level_;
    std::string viewer_speed_{"1.0"};
    std::string duration_;
    levels::PresentationMode presentation_mode_{levels::PresentationMode::Visual};

    VirtualArray<CatalogControl> levels_;
};
}
