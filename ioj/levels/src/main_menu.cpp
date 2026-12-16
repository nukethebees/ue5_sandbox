#include <ioj/menu/main_menu.h>

#include <ioj/build_configuration.h>
#include <ioj/duration.h>
#include <ioj/input/logical/flight_controls.h>
#include <ioj/settings/setting_control_kind.h>

#include <algorithm>
#include <cassert>
#include <charconv>
#include <string_view>
#include <system_error>
#include <utility>

namespace ioj {
auto settings_category(MainMenuItem page) -> std::optional<GameSettingCategory> {
    switch (page) {
        case MainMenuItem::Video:
            return GameSettingCategory::Video;
        case MainMenuItem::Audio:
            return GameSettingCategory::Audio;
        case MainMenuItem::Gameplay:
            return GameSettingCategory::Gameplay;
        case MainMenuItem::Accessibility:
            return GameSettingCategory::Accessibility;
        case MainMenuItem::Controls:
            return GameSettingCategory::Controls;
        default:
            return {};
    }
}

namespace {
auto parse_number(std::string_view text) -> std::optional<double> {
    if (text.starts_with('+')) {
        text.remove_prefix(1);
    }
    double value{};
    auto const end{text.data() + text.size()};
    auto const result{std::from_chars(text.data(), end, value, std::chars_format::fixed)};
    if (result.ec != std::errc{} || result.ptr != end) {
        return {};
    }
    return value;
}
}
auto MainMenu::launch_speed() const -> std::string const& {
    return category_ == levels::authoring::LevelCatalogCategory::Benchmark ? benchmark_speed_
                                                                           : viewer_speed_;
}
auto MainMenu::speed_value() const -> std::optional<double> {
    auto value{parse_number(launch_speed())};
    return value && levels::launch::TimeScale::valid(*value) ? value : std::nullopt;
}
auto MainMenu::duration_value() const -> std::optional<double> {
    auto value{parse_number(duration_)};
    return value && PositiveFinite<double>::valid(*value) ? value : std::nullopt;
}
auto MainMenu::launch_options() const -> std::optional<levels::LaunchOptions> {
    levels::LaunchOptions options;
    using Category = levels::authoring::LevelCatalogCategory;
    if (category_ == Category::Playable) {
        return options;
    }
    auto const speed{speed_value()};
    auto const seconds{duration_value()};
    if (!speed || (!duration_.empty() && !seconds)) {
        return {};
    }
    options.requested_time_scale = levels::launch::TimeScale::make(*speed);
    if (seconds) {
        options.simulated_duration = Duration::make(*seconds);
    }
    options.presentation_mode = presentation_mode_;
    options.control_context = category_ == Category::Benchmark ? levels::ControlContext::Benchmark
                                                               : levels::ControlContext::Observer;
    return options;
}

auto MainMenu::binding_rows() const -> std::vector<ControlBindingRow> {
    std::vector<ControlBindingRow> rows;
    for (auto const& control : flight_controls()) {
        if (is_gamepad_mapping(control.mapping) == (device_ == GameSettingDevice::Controller)) {
            rows.push_back({control, draft_.pending().controls.bindings[control.mapping]});
        }
    }
    return rows;
}

auto MainMenu::navigation_blocked() const -> bool {
    return transaction_ != SettingsTransaction::Editing ||
           draft_.binding_edit().prompt != BindingPrompt::Closed ||
           profile_page_ == ProfilePage::Create;
}
void MainMenu::restart_display_deadline() {
    display_deadline_ = std::chrono::steady_clock::now() + std::chrono::seconds{15};
}
void MainMenu::replace_catalog(std::vector<CatalogControl> entries,
                               PlayerSettingsView const& settings) {
    levels_ = std::move(entries);
    auto const visible{[this](auto const& row) { return row.visible_in(category_); }};
    auto const selected{std::ranges::find(levels_, selected_level_, &CatalogControl::id)};
    if (selected == levels_.end() || !visible(*selected)) {
        auto const first{std::ranges::find_if(levels_, visible)};
        selected_level_ = first == levels_.end() ? std::string{} : first->id;
        if (focus_.kind == MenuTarget::Kind::Level) {
            select(primary_target(settings));
        }
    }
}
void MainMenu::replace_profiles(std::vector<std::string> ids, std::string_view active_id) {
    profile_ids_ = std::move(ids);
    active_profile_id_ = active_id;
    if (!std::ranges::contains(profile_ids_, selected_profile_id_)) {
        selected_profile_id_ = active_profile_id_;
    }
}
void MainMenu::replace_outcomes(std::vector<std::string> ids) {
    outcome_ids_ = std::move(ids);
    if (!std::ranges::contains(outcome_ids_, selected_outcome_)) {
        selected_outcome_ = outcome_ids_.empty() ? std::string{} : outcome_ids_.front();
    }
}
auto MainMenu::pause_item() const -> host::PauseMenuItem {
    return page_ == MainMenuItem::Controls ? host::PauseMenuItem::Controls
                                           : host::PauseMenuItem::Audio;
}
auto MainMenu::select_pause_item(host::PauseMenuItem item) -> bool {
    if (screen_ != MenuScreen::Pause || navigation_blocked() || item == pause_item() ||
        focus_ == MenuTarget{item}) {
        return false;
    }
    focus_ = item;
    return true;
}
auto MainMenu::navigate_pause(MenuCommand command) -> std::optional<host::PauseMenuItem> {
    if (navigation_blocked()) {
        return {};
    }
    using enum MenuCommand;
    switch (command) {
        case Back:
            return host::PauseMenuItem::Resume;
        case Accept:
            return focus_.pause_item();
        case Right:
            return pause_item();
        case Left:
            break;
        default:
            do {
                focus_ = command == Up || command == Previous ? cycle_previous(focus_.pause_item())
                                                              : cycle_next(focus_.pause_item());
            } while (focus_.pause_item() == pause_item());
            break;
    }
    return {};
}
void MainMenu::begin_level() {
    selected_benchmark_action_ = host::BenchmarkAction::ToggleSimulation;
    open(MenuScreen::Closed);
}
auto MainMenu::next_benchmark_action() -> host::BenchmarkAction {
    using enum host::BenchmarkAction;
    selected_benchmark_action_ = selected_benchmark_action_ == End ? ToggleSimulation : End;
    return selected_benchmark_action_;
}
void MainMenu::open(MenuScreen next, bool content) {
    screen_ = next;
    page_ = next == MenuScreen::Pause ? MainMenuItem::Audio : MainMenuItem::SelectLevel;
    focus_ = next == MenuScreen::Completion ? MenuTarget{MenuControl::ReturnToLevels}
                                            : MenuTarget{page_};
    if (next == MenuScreen::Pause) {
        focus_ = host::PauseMenuItem::Resume;
    }
    if (content && next == MenuScreen::Main) {
        focus_ = MenuTarget{MenuTarget::Kind::Level, selected_level_};
    }
    category_ = levels::authoring::LevelCatalogCategory::Playable;
    settings_prompt_ = {};
    transaction_ = {};
    profile_page_ = ProfilePage::Browse;
    draft_.cancel();
}

void MainMenu::select_page(MainMenuItem item) {
    page_ = item;
    if (screen_ == MenuScreen::Main) {
        focus_ = item;
    }
}

auto MainMenu::confirm_navigation(MenuDestination destination) -> bool {
    assert(!navigation_blocked());
    auto const current{screen_ == MenuScreen::Pause ? MenuDestination::make_pause_item(pause_item())
                                                    : MenuDestination::make_page(page_)};
    if (destination == current || !draft_.is_dirty()) {
        return false;
    }

    settings_prompt_.destination = destination;
    set_transaction(SettingsTransaction::ConfirmLeave);
    return true;
}

auto MainMenu::dismiss_settings_prompt() -> MenuDestination {
    assert(transaction_ == SettingsTransaction::ConfirmLeave ||
           transaction_ == SettingsTransaction::Saving);
    transaction_ = SettingsTransaction::Closing;
    return std::exchange(settings_prompt_.destination, MenuDestination::make_none());
}

auto MainMenu::close_settings_prompt(SettingsPromptResult result) -> MenuUpdate {
    assert(transaction_ == SettingsTransaction::Closing);
    if (result == SettingsPromptResult::Discard) {
        draft_.cancel();
    }

    set_transaction(SettingsTransaction::Editing);
    return {focus_,
            result == SettingsPromptResult::Saved ? MenuOperation::RefreshSettings
                                                  : MenuOperation::Focus};
}

auto MainMenu::display_seconds_remaining() const -> int {
    return static_cast<int>(
        std::max<std::int64_t>(0,
                               std::chrono::ceil<std::chrono::seconds>(
                                   display_deadline_ - std::chrono::steady_clock::now())
                                   .count()));
}

void MainMenu::set_transaction(SettingsTransaction next) {
    if (next == transaction_) {
        return;
    }
    if (next == SettingsTransaction::Editing) {
        focus_ = settings_prompt_.return_focus;
        settings_prompt_.destination = MenuDestination::make_none();
    } else {
        if (transaction_ == SettingsTransaction::Editing) {
            settings_prompt_.return_focus = focus_;
        }
        if (next != SettingsTransaction::Saving) {
            focus_ = next == SettingsTransaction::ConfirmLeave ? MenuControl::Save
                                                               : MenuControl::KeepDisplay;
        }
    }
    transaction_ = next;
}

void MainMenu::select_profile_page(ProfilePage next) {
    profile_page_ = next;
    profile_display_name_.clear();
    focus_ = next == ProfilePage::Create ? MenuControl::ProfileName : MenuControl::CreateProfile;
}

auto MainMenu::select(MenuTarget target) -> MenuUpdate {
    focus_ = std::move(target);
    return {focus_, MenuOperation::Focus};
}

auto MainMenu::content_targets(PlayerSettingsView const& settings) const
    -> std::vector<MenuTarget> {
    using enum MenuControl;
    if (screen_ == MenuScreen::Completion) {
        return {ReturnToLevels};
    }
    if (transaction_ == SettingsTransaction::ConfirmLeave) {
        return {Save, Discard, Stay};
    }
    if (transaction_ == SettingsTransaction::ConfirmDisplay) {
        return {KeepDisplay, RevertDisplay};
    }
    if (profile_page_ == ProfilePage::Create) {
        return {ProfileName, CancelCreate, ConfirmCreate};
    }
    std::vector<MenuTarget> targets;
    if (page_ == MainMenuItem::SelectLevel) {
        using Category = levels::authoring::LevelCatalogCategory;
        targets = {Category::Playable, Category::BattleViewer, Category::Benchmark};
        bool can_launch{};
        for (auto const& level : levels_) {
            if (level.visible_in(category_)) {
                targets.emplace_back(MenuTarget{MenuTarget::Kind::Level, level.id});
                if (level.id == selected_level_) {
                    can_launch = level.unlocked;
                }
            }
        }
        if (category_ != Category::Playable) {
            targets.insert(targets.end(), {BattleSpeed, BattleDuration, SimulationOnly});
        }
        if (can_launch && launch_options()) {
            targets.emplace_back(Launch);
        }
    } else if (page_ == MainMenuItem::DataArchive) {
        for (auto const& id : profile_ids_) {
            targets.emplace_back(MenuTarget{MenuTarget::Kind::Profile, id});
        }
        for (auto const& id : outcome_ids_) {
            targets.emplace_back(MenuTarget{MenuTarget::Kind::Outcome, id});
        }
        if (!selected_profile_id_.empty() && selected_profile_id_ != active_profile_id_) {
            targets.emplace_back(ActivateProfile);
        }
        targets.emplace_back(CreateProfile);
        if (!shipping) {
            targets.emplace_back(ResetProfile);
        }
        targets.emplace_back(RefreshProfiles);
    } else if (auto group{settings_category(page_)}) {
        if (page_ == MainMenuItem::Controls) {
            targets = {GameSettingDevice::KeyboardMouse, GameSettingDevice::Controller};
        }
        for (auto const& row : game_setting_descriptors()) {
            if (row.category == *group &&
                (row.device == GameSettingDevice::Shared || row.device == device_) &&
                row.control_kind != SettingControlKind::Custom &&
                settings.is_available(draft_.pending(), row.id)) {
                targets.emplace_back(row.id);
            }
        }
        if (page_ == MainMenuItem::Controls) {
            for (auto const& row : flight_controls()) {
                if (is_gamepad_mapping(row.mapping) == (device_ == GameSettingDevice::Controller)) {
                    targets.emplace_back(row.mapping);
                }
            }
        }
        if (!draft_.is_at_defaults(*group)) {
            targets.emplace_back(ResetCategory);
        }
        if (draft_.is_dirty()) {
            targets.emplace_back(Apply);
        }
    }
    return targets;
}

auto MainMenu::primary_target(PlayerSettingsView const& settings) const -> MenuTarget {
    if (page_ == MainMenuItem::SelectLevel && transaction_ == SettingsTransaction::Editing) {
        return selected_level_.empty() ? MenuTarget{category_}
                                       : MenuTarget{MenuTarget::Kind::Level, selected_level_};
    }
    if (page_ == MainMenuItem::DataArchive && profile_page_ == ProfilePage::Browse &&
        !selected_profile_id_.empty()) {
        return MenuTarget{MenuTarget::Kind::Profile, selected_profile_id_};
    }
    auto targets{content_targets(settings)};
    return targets.empty() ? MenuTarget{page_} : std::move(targets.front());
}

auto MainMenu::edit_text(MenuControl control, std::string text) -> std::optional<MenuUpdate> {
    if (!accepts_input()) {
        return {};
    }
    if (control == MenuControl::ProfileName && profile_page_ == ProfilePage::Create) {
        profile_display_name_ = std::move(text);
    } else if (page_ == MainMenuItem::SelectLevel &&
               category_ != levels::authoring::LevelCatalogCategory::Playable) {
        auto const last{text.find_last_not_of(" \t\r\n")};
        if (last == std::string::npos) {
            text.clear();
        } else {
            text.erase(last + 1);
            text.erase(0, text.find_first_not_of(" \t\r\n"));
        }
        if (control == MenuControl::BattleDuration) {
            duration_ = std::move(text);
        } else if (control == MenuControl::BattleSpeed) {
            (category_ == levels::authoring::LevelCatalogCategory::Benchmark ? benchmark_speed_
                                                                             : viewer_speed_) =
                std::move(text);
        } else {
            return {};
        }
        return MenuUpdate{control, MenuOperation::RefreshSettings};
    }
    return {};
}

auto MainMenu::activate(MenuTarget target,
                        PlayerSettingsView const& settings,
                        std::span<ScreenResolution const> resolutions)
    -> std::optional<MenuUpdate> {
    if (!accepts_input()) {
        return {};
    }
    if (target.kind == MenuTarget::Kind::Binding) {
        auto const choice{target.binding()};
        if (!draft_.binding_action_available(choice)) {
            return {};
        }
        draft_.choose_binding_action(choice);
        return MenuUpdate{draft_.binding_edit().mapping, MenuOperation::BindingPrompt};
    }
    if (target.kind == MenuTarget::Kind::Page) {
        if (screen_ != MenuScreen::Main || navigation_blocked()) {
            return {};
        }
        return MenuUpdate{std::move(target), MenuOperation::Activate};
    }
    if (draft_.binding_edit().prompt != BindingPrompt::Closed ||
        !std::ranges::contains(content_targets(settings), target)) {
        return {};
    }
    focus_ = target;
    if (target.kind == MenuTarget::Kind::Control) {
        using enum MenuControl;
        switch (target.control()) {
            case ResetCategory: {
                auto const category{settings_category(page_)};
                if (category) {
                    draft_.reset_category(*category);
                    if (*category == GameSettingCategory::Video) {
                        if (!settings.is_available(draft_.pending(), GameSetting::WindowMode)) {
                            draft_.set_setting(GameSetting::WindowMode,
                                               draft_.applied().video.window_mode);
                        } else if (draft_.pending().video.window_mode ==
                                   GameWindowMode::Fullscreen) {
                            draft_.set_setting(GameSetting::WindowMode, GameWindowMode::Borderless);
                        }
                        if (!settings.is_available(draft_.pending(), GameSetting::Resolution)) {
                            draft_.set_setting(GameSetting::Resolution,
                                               draft_.applied().video.resolution);
                        }
                    }
                }
                return MenuUpdate{target, MenuOperation::RefreshSettings};
            }
            default:
                break;
        }
    }
    if (target == MenuTarget{MenuControl::SimulationOnly}) {
        presentation_mode_ = presentation_mode_ == levels::PresentationMode::Visual
                               ? levels::PresentationMode::SimulationOnly
                               : levels::PresentationMode::Visual;
    }
    if (target == MenuTarget{MenuControl::CreateProfile} ||
        target == MenuTarget{MenuControl::CancelCreate}) {
        select_profile_page(target == MenuTarget{MenuControl::CreateProfile} ? ProfilePage::Create
                                                                             : ProfilePage::Browse);
    }
    if (target.kind == MenuTarget::Kind::Setting) {
        auto const setting{target.setting()};
        auto const& row{game_setting_descriptor(setting)};
        if (row.control_kind == SettingControlKind::Toggle) {
            settings.set_setting(draft_, setting, !draft_.value<bool>(setting), resolutions);
            return MenuUpdate{target, MenuOperation::RefreshSettings};
        }
        if (row.control_kind == SettingControlKind::Choice) {
            return navigate(MenuCommand::Right, settings, resolutions);
        }
        return {};
    }
    if (target.kind == MenuTarget::Kind::Mapping) {
        auto const mapping{target.mapping()};
        draft_.manage_binding(mapping);
    }
    if (target.kind == MenuTarget::Kind::Device) {
        auto const selected{target.device()};
        device_ = selected;
    }
    if (target.kind == MenuTarget::Kind::Category) {
        auto const selected{target.category()};
        category_ = selected;
        auto first{std::ranges::find_if(
            levels_, [this](auto const& level) { return level.visible_in(category_); })};
        selected_level_ = first == levels_.end() ? std::string{} : first->id;
    }
    if (target.is_row()) {
        switch (target.kind) {
            case MenuTarget::Kind::Level:
                selected_level_ = target.id;
                break;
            case MenuTarget::Kind::Profile:
                selected_profile_id_ = target.id;
                break;
            case MenuTarget::Kind::Outcome:
                selected_outcome_ = target.id;
                break;
            default:
                std::unreachable();
        }
    }
    return MenuUpdate{std::move(target), MenuOperation::Activate};
}

auto MainMenu::navigate(MenuCommand command,
                        PlayerSettingsView const& settings,
                        std::span<ScreenResolution const> resolutions)
    -> std::optional<MenuUpdate> {
    using enum MenuCommand;
    if (!accepts_input()) {
        return {};
    }
    if (command == Accept) {
        if (focus_ == MenuTarget{MenuControl::ProfileName}) {
            return activate(MenuControl::ConfirmCreate, settings, resolutions);
        }
        if (focus_ == MenuTarget{MenuControl::BattleSpeed} ||
            focus_ == MenuTarget{MenuControl::BattleDuration}) {
            return navigate(Next, settings, resolutions);
        }
        return activate(focus_, settings, resolutions);
    }
    if (command == Back) {
        if (transaction_ == SettingsTransaction::ConfirmLeave) {
            return activate(MenuControl::Stay, settings, resolutions);
        }
        if (transaction_ == SettingsTransaction::ConfirmDisplay) {
            return activate(MenuControl::RevertDisplay, settings, resolutions);
        }
        if (profile_page_ == ProfilePage::Create) {
            return activate(MenuControl::CancelCreate, settings, resolutions);
        }
        if (screen_ == MenuScreen::Main) {
            return select(page_);
        }
        return {};
    }
    auto const backward{command == Previous || command == Up || command == Left};
    if (focus_.kind == MenuTarget::Kind::Page) {
        auto const item{focus_.page()};
        if (command == Right) {
            return select(primary_target(settings));
        }
        if (command == Left) {
            return {};
        }
        return select(backward ? cycle_previous(item) : cycle_next(item));
    }
    auto targets{content_targets(settings)};
    if (targets.empty()) {
        return {};
    }
    if (command == Left || command == Right) {
        if (focus_.kind == MenuTarget::Kind::Setting) {
            auto const setting{focus_.setting()};
            auto const& row{game_setting_descriptor(setting)};
            switch (row.control_kind) {
                case SettingControlKind::FloatRange: {
                    auto const current{draft_.value<float>(setting)};
                    auto const value{std::clamp(
                        current + (backward ? -row.step : row.step), row.minimum, row.maximum)};
                    settings.set_setting(draft_, setting, static_cast<float>(value), resolutions);
                    break;
                }
                case SettingControlKind::Choice: {
                    bool has_choices{};
                    settings.visit_choices(
                        draft_.pending(),
                        setting,
                        resolutions,
                        [&](auto current, auto const& choices) {
                            if (choices.empty()) {
                                return;
                            }
                            has_choices = true;
                            auto const it{std::ranges::find(
                                choices, current, &GameSettingChoice<decltype(current)>::value)};
                            auto const index{it == choices.end() ? 0 : it - choices.begin()};
                            auto const count{choices.size()};
                            auto const next{(index + count + (backward ? -1 : 1)) % count};
                            settings.set_setting(draft_, setting, choices[next].value, resolutions);
                        });
                    if (!has_choices) {
                        return {};
                    }
                    break;
                }
                case SettingControlKind::Toggle:
                    settings.set_setting(draft_, setting, !backward, resolutions);
                    break;
                default:
                    visit_game_setting(
                        setting,
                        [&](auto value) {
                            settings.set_setting(draft_, setting, value, resolutions);
                        },
                        draft_.pending());
                    break;
            }

            return MenuUpdate{focus_, MenuOperation::RefreshSettings};
        }
        using Category = levels::authoring::LevelCatalogCategory;
        if (focus_.kind == MenuTarget::Kind::Category) {
            auto const tab{focus_.category()};
            auto index{static_cast<int>(tab) + (backward ? -1 : 1)};
            if (index >= 0 && index <= static_cast<int>(Category::Benchmark)) {
                return activate(static_cast<Category>(index), settings, resolutions);
            }
        }
        if (focus_.is_row()) {
            auto const* row{&focus_};
            if (!backward && row->kind == MenuTarget::Kind::Profile && !outcome_ids_.empty()) {
                return select(MenuTarget{MenuTarget::Kind::Outcome, selected_outcome_});
            }
            if (backward && row->kind == MenuTarget::Kind::Outcome) {
                return select(MenuTarget{MenuTarget::Kind::Profile, selected_profile_id_});
            }
        }
        if (backward && screen_ == MenuScreen::Main &&
            transaction_ == SettingsTransaction::Editing && profile_page_ == ProfilePage::Browse) {
            return select(page_);
        }
    }
    if (command == Down && focus_.kind == MenuTarget::Kind::Category) {
        return select(primary_target(settings));
    }
    if (command == Up || command == Down) {
        if (focus_.is_row()) {
            auto const* row{&focus_};
            std::erase_if(targets, [row](auto const& target) { return target.kind != row->kind; });
            if (row->kind == MenuTarget::Kind::Level && !targets.empty() && command == Up &&
                focus_ == targets.front()) {
                return select(category_);
            }
        }
    }
    auto it{std::ranges::find(targets, focus_)};
    if (it == targets.end()) {
        return select(primary_target(settings));
    }
    auto index{static_cast<std::size_t>(it - targets.begin())};
    index = (index + (backward ? targets.size() - 1 : 1)) % targets.size();
    return select(std::move(targets[index]));
}
}
