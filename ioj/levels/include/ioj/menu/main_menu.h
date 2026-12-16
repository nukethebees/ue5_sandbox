#pragma once

#include <ioj/input/input_actions.h>
#include <ioj/input/logical/actions.h>
#include <ioj/input/logical/flight_controls.h>
#include <ioj/input/physical/physical_key.h>
#include <ioj/levels/launch_options.h>
#include <ioj/levels/level_catalog_category.h>
#include <ioj/menu/menu_destination.h>
#include <ioj/settings/game_settings_edit_state.h>
#include <ioj/settings/player_settings_view.h>

#include <chrono>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ioj {
auto settings_category(MainMenuItem page) -> std::optional<GameSettingCategory>;

enum class MenuScreen : std::uint8_t { Main, Pause, Completion, Closed };
enum class SettingsTransaction : std::uint8_t {
    Editing,
    ConfirmLeave,
    ConfirmDisplay,
    Saving,
    Closing
};
enum class ProfilePage : std::uint8_t { Browse, Create };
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
        Level,
        Profile,
        Outcome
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
    MenuTarget(Kind row_kind, std::string row_id)
        : kind{row_kind}
        , id{std::move(row_id)} {}
    auto operator==(MenuTarget const&) const -> bool = default;
    auto is_row() const -> bool {
        return kind == Kind::Level || kind == Kind::Profile || kind == Kind::Outcome;
    }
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
    bool unlocked;

    auto visible_in(levels::authoring::LevelCatalogCategory tab) const -> bool {
        using enum levels::authoring::LevelCatalogCategory;
        return category == (tab == Benchmark ? BattleViewer : tab);
    }
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

struct ControlBindingRow {
    FlightControlDescriptor const& control;
    PhysicalKey current_key;
};

class MainMenu {
  public:
    auto screen() const -> MenuScreen { return screen_; }
    auto page() const -> MainMenuItem { return page_; }
    auto focus() const -> MenuTarget const& { return focus_; }
    auto transaction() const -> SettingsTransaction { return transaction_; }
    auto display_deadline() const -> std::chrono::steady_clock::time_point {
        return display_deadline_;
    }
    auto selected_level() const -> std::string const& { return selected_level_; }
    auto selected_profile_id() const -> std::string const& { return selected_profile_id_; }
    auto navigation_blocked() const -> bool;
    auto launch_options() const -> std::optional<levels::LaunchOptions>;

    auto settings_draft() -> GameSettingsEditState& { return draft_; }
    auto profile_display_name() const -> std::string const& { return profile_display_name_; }
    void remember_level(std::string id) { selected_level_ = std::move(id); }
    void select_profile(std::string_view id) { selected_profile_id_ = id; }
    void restart_display_deadline();
    void clear_catalog() { levels_.clear(); }
    void replace_catalog(std::vector<CatalogControl> entries, PlayerSettingsView const& settings);
    void replace_profiles(std::vector<std::string> ids, std::string_view active_id);
    void replace_outcomes(std::vector<std::string> ids);

    auto pause_item() const -> host::PauseMenuItem;
    auto selected_benchmark_action() const -> host::BenchmarkAction {
        return selected_benchmark_action_;
    }
    auto next_benchmark_action() -> host::BenchmarkAction;
    void begin_level();
    auto select_pause_item(host::PauseMenuItem item) -> bool;
    auto navigate_pause(MenuCommand command) -> std::optional<host::PauseMenuItem>;
    void open(MenuScreen next, bool content = false);
    void select_page(MainMenuItem item);
    auto confirm_navigation(MenuDestination destination) -> bool;
    auto dismiss_settings_prompt() -> MenuDestination;
    auto close_settings_prompt(SettingsPromptResult result) -> MenuUpdate;
    void set_transaction(SettingsTransaction next);
    void select_profile_page(ProfilePage next);
    auto navigate(MenuCommand command,
                  PlayerSettingsView const& settings,
                  std::span<ScreenResolution const> resolutions) -> std::optional<MenuUpdate>;
    auto edit_text(MenuControl control, std::string text) -> std::optional<MenuUpdate>;
    auto activate(MenuTarget target,
                  PlayerSettingsView const& settings,
                  std::span<ScreenResolution const> resolutions) -> std::optional<MenuUpdate>;
    auto content_targets(PlayerSettingsView const& settings) const -> std::vector<MenuTarget>;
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
    struct SettingsPrompt {
        MenuTarget return_focus{MainMenuItem::SelectLevel};
        MenuDestination destination{MenuDestination::make_none()};
    };

    auto binding_rows() const -> std::vector<ControlBindingRow>;
    auto display_seconds_remaining() const -> int;
    auto launch_speed() const -> std::string const&;
    auto speed_value() const -> std::optional<double>;
    auto duration_value() const -> std::optional<double>;
    auto accepts_input() const -> bool {
        return screen_ != MenuScreen::Closed && transaction_ != SettingsTransaction::Saving &&
               transaction_ != SettingsTransaction::Closing;
    }

    GameSettingsEditState draft_;
    MenuScreen screen_{MenuScreen::Main};
    MainMenuItem page_{MainMenuItem::SelectLevel};
    MenuTarget focus_{MainMenuItem::SelectLevel};
    SettingsTransaction transaction_{};
    GameSettingDevice device_{GameSettingDevice::KeyboardMouse};
    levels::authoring::LevelCatalogCategory category_{};
    std::string selected_level_;
    std::string selected_profile_id_;
    std::string selected_outcome_;
    ProfilePage profile_page_{};
    std::chrono::steady_clock::time_point display_deadline_{};
    std::string viewer_speed_{"1.0"};
    std::string benchmark_speed_{"10.0"};
    std::string duration_;
    levels::PresentationMode presentation_mode_{levels::PresentationMode::Visual};

    SettingsPrompt settings_prompt_;
    host::BenchmarkAction selected_benchmark_action_{host::BenchmarkAction::ToggleSimulation};
    std::vector<CatalogControl> levels_;
    std::vector<std::string> profile_ids_;
    std::vector<std::string> outcome_ids_;
    std::string active_profile_id_;
    std::string profile_display_name_;
};
}
