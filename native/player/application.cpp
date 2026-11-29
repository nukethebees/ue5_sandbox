#include "player/application.h"

#include "player/engine.h"
#include "player/input/input_command.h"
#include "player/input/input_system.h"
#include "player/level_controls.h"
#include "player/window.h"
#include <ioj/bridge/completed_level.h>
#include <ioj/bridge/level_catalog.h>
#include <ioj/bridge/level_frame.h>
#include <ioj/files.h>
#include <ioj/levels/authoring/definition_reader.h>
#include <ioj/menu/player_menu.h>
#include <ioj/presentation/level_catalog.h>
#include <ioj/presentation/profile_view.h>
#include <ioj/profiles/level_score.h>
#include <ioj/profiles/sample_profile_records.h>
#include <ioj/sim/levels/level_sim.h>
#include <ioj/sim/levels/level_simulation_builder.h>
#include <ioj/system_capabilities.h>

#include <sbx/memory_resource.h>

#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstddef>
#include <cstdio>
#include <exception>
#include <expected>
#include <filesystem>
#include <format>
#include <iterator>
#include <print>
#include <ranges>
#include <string>
#include <utility>

namespace ioj {
namespace {
auto lifecycle_failure(host::UnrealMessageKind kind) -> char const* {
    using enum host::UnrealMessageKind;
    switch (kind) {
        case CriticalError:
            return "Unreal reported a critical error";
        case MainMenuFailed:
            return "Unreal could not initialize the main menu. See the game log.";
        case PausePresentationFailed:
            return "Could not present the pause menu. See the game log.";
        default:
            return nullptr;
    }
}
}
/* **************************************** */
// Process lifecycle
/* **************************************** */
Application::Application(Window window,
                         PlayerSettings settings,
                         profiles::ProfileManager profiles,
                         std::filesystem::path scripts_directory,
                         RunMode run_mode)
    : window_{std::move(window)}
    , settings_{std::move(settings)}
    , profiles_{std::move(profiles)}
    , input_{*window_.sdl_window(), settings_.applied().controls, endpoint_}
    , scripts_directory_{std::move(scripts_directory)}
    , run_mode_{run_mode} {
    profile_browser_.refresh(profiles_);
    menu_.settings_draft().begin(settings_.applied(), settings_.defaults());
}

auto Application::run(std::wstring const& engine_command_line,
                      std::filesystem::path const& level_path) -> ApplicationResult {
    endpoint_.clear();
    auto const capabilities{query_system_capabilities()};
    endpoint_.present_capabilities(capabilities);
    endpoint_.present_keyboard(input_.keyboard());
    endpoint_.present_menu(menu_.presentation());
    publish_settings();
    host::UnrealMessages incoming{};
    if (auto result{start_engine(
            window_, engine_command_line, settings_.launch_display_mode(), endpoint_, incoming)};
        !result) {
        return result;
    }

    ApplicationResult play_result;
    try {
        play_result = play(level_path, incoming);
    } catch (std::exception const& error) {
        play_result = std::unexpected{std::string{error.what()}};
    } catch (...) {
        play_result = std::unexpected{"Unexpected exception while running the game"};
    }

    auto shutdown_result{shutdown_engine(window_, endpoint_, incoming)};
    for (auto const message : incoming.order) {
        if (auto const* error{lifecycle_failure(message.kind)}) {
            if (shutdown_result) {
                shutdown_result = std::unexpected{std::string{error}};
            } else {
                std::format_to(std::back_inserter(shutdown_result.error()), "; {}", error);
            }
        }
    }
    if (!play_result && !shutdown_result) {
        std::format_to(std::back_inserter(play_result.error()), "; {}", shutdown_result.error());
    }

    if (!play_result) {
        return play_result;
    }

    return shutdown_result;
}

/* **************************************** */
// Endpoint replies
/* **************************************** */
auto Application::is_control(LoopResult const& result, LoopControl control) -> bool {
    auto const* value{result ? std::get_if<LoopControl>(&*result) : nullptr};
    return value && *value == control;
}
void Application::apply_level_resume(LoopResult& next, LevelControls& level) {
    if (!is_control(next, LoopControl::Resume)) {
        return;
    }

    if (phase_ == PresentationPhase::Presenting) {
        level.set_simulation_mode(levels::LaunchMode::Running);
        menu_.open(MenuScreen::Closed);
        endpoint_.present_menu(menu_.presentation());
        endpoint_.send(host::NativeMessageKind::ClosePause);
    }
    next = LoopControl::Continue;
}
void Application::collect_result(LoopResult& result, LoopResult next) {
    if (is_control(next, LoopControl::Continue) || is_control(next, LoopControl::Resume)) {
        return;
    }
    if (!result && !next) {
        std::format_to(std::back_inserter(result.error()), "; {}", next.error());
    } else if (!next || (result && is_control(next, LoopControl::Quit)) ||
               is_control(result, LoopControl::Continue)) {
        result = std::move(next);
    }
}
auto Application::stopped_result(LoopResult result) const -> ApplicationResult {
    if (!result) {
        return std::unexpected{std::move(result.error())};
    }
    assert(is_control(result, LoopControl::Ready) || is_control(result, LoopControl::Quit));
    if (run_mode_ == RunMode::ExitWhenReady && !is_control(result, LoopControl::Ready)) {
        return std::unexpected{"Engine exited before readiness"};
    }
    return {};
}
auto Application::consume_replies(host::UnrealMessages const& incoming,
                                  LevelControls* level,
                                  LoopResult result) -> LoopResult {
    auto const& menu{menu_.presentation()};
    auto const collect_reply = [&](LoopResult next) {
        if (level) {
            apply_level_resume(next, *level);
        }
        collect_result(result, std::move(next));
    };

    std::string world_error;
    for (auto const [kind, index] : incoming.order) {
        using enum host::UnrealMessageKind;
        switch (kind) {
            case MainMenuReady:
                if (phase_ == PresentationPhase::Starting ||
                    phase_ == PresentationPhase::Returning) {
                    phase_ = PresentationPhase::MainMenu;
                }
                break;
            case LevelWorldReady:
                if (phase_ == PresentationPhase::AwaitingWorld) {
                    phase_ = PresentationPhase::Initializing;
                }
                break;
            case LevelWorldReleased:
                if (phase_ == PresentationPhase::Initializing ||
                    phase_ == PresentationPhase::Presenting) {
                    phase_ = PresentationPhase::Released;
                    world_error = "Level world was released unexpectedly";
                }
                break;
            case ExitRequested:
                collect_reply(LoopControl::Quit);
                break;
            case Hit:
                if (auto update{menu_.activate(incoming.hits[index].copy(),
                                               settings_.view(),
                                               window_.supported_resolutions())}) {
                    collect_reply(apply_menu(std::move(*update)));
                }
                break;
            case Action:
                if (level && phase_ == PresentationPhase::Presenting) {
                    collect_reply(handle_action(incoming.actions[index], *level));
                }
                break;
            case PauseInteraction: {
                auto const event{incoming.pause_events[index]};
                if (menu.screen != MenuScreen::Pause) {
                    break;
                }
                switch (event.kind) {
                    case host::PauseWidgetEventKind::Activate:
                        if (!menu.navigation_blocked()) {
                            collect_reply(choose_pause(event.item));
                        }
                        break;
                    case host::PauseWidgetEventKind::Select:
                        if (menu_.select_pause_item(event.item)) {
                            endpoint_.present_menu(menu);
                        }
                        break;
                    case host::PauseWidgetEventKind::ContentFocused:
                        if (!menu.navigation_blocked() &&
                            menu.focus.kind == MenuTarget::Kind::PauseItem) {
                            menu_.select(menu_.primary_target(settings_.view()));
                            endpoint_.present_menu(menu);
                        }
                        break;
                }
                break;
            }
            case Setting: {
                auto const& change{incoming.settings[index]};
                if (!menu.navigation_blocked() &&
                    settings_.view().set_setting(menu_.settings_draft(),
                                                 change.setting,
                                                 change.value,
                                                 window_.supported_resolutions())) {
                    menu_.select(change.setting);
                    present_menu({menu.focus, MenuOperation::RefreshSettings});
                }
                break;
            }
            case EditText: {
                auto const& edit{incoming.edits[index]};
                if (auto update{menu_.edit_text(edit.control, std::string{edit.value})}) {
                    present_menu(std::move(*update));
                }
                break;
            }
            case RefreshCatalog:
                publish_catalog();
                break;
            case RefreshProfiles:
                profile_action(MenuControl::RefreshProfiles);
                break;
            case ResetTestProfile:
                profile_action(MenuControl::ResetProfile);
                break;
            case SimulationMode:
                if (level && phase_ == PresentationPhase::Presenting &&
                    menu.screen != MenuScreen::Pause) {
                    level->set_simulation_mode(incoming.simulation_modes[index]);
                }
                break;
            case ViewportApplied:
                collect_reply(finish_viewport(incoming.viewport_results[index]));
                break;
            case Applied:
                collect_reply(finish_preferences(incoming.settings_results[index]));
                break;
            case LevelInitialized: {
                if (!level || (phase_ != PresentationPhase::Initializing &&
                               phase_ != PresentationPhase::AwaitingWorld)) {
                    break;
                }
                auto const& error{incoming.level_results[index]};
                if (!error.empty()) {
                    phase_ = PresentationPhase::Released;
                    world_error = error;
                    break;
                }
                phase_ = PresentationPhase::Presenting;
                auto const mode{level->launch_mode};
                if (mode == levels::LaunchMode::Running) {
                    level->set_simulation_mode(mode);
                } else if (level->context == levels::ControlContext::Player ||
                           level->context == levels::ControlContext::Observer) {
                    collect_reply(handle_action(host::PlayerAction::OpenPause, *level));
                }
                level->previous_frame = std::chrono::steady_clock::now();
                break;
            }
            case MainMenuFailed:
            case CriticalError:
            case PausePresentationFailed:
                collect_reply(std::unexpected{lifecycle_failure(kind)});
                break;
        }
    }
    if (!world_error.empty()) {
        if (!result || is_control(result, LoopControl::Quit)) {
            collect_reply(std::unexpected{std::move(world_error)});
        } else {
            return MainMenuRequest{std::move(world_error)};
        }
    }
    return result;
}

/* **************************************** */
// Input and menu navigation
/* **************************************** */
auto Application::menu_route() const -> InputRoute {
    auto const& menu{menu_.presentation()};
    return {InputContext::Menu, menu.screen == MenuScreen::Pause && !menu.navigation_blocked()};
}
auto Application::level_route(LevelControls const& level) const -> InputRoute {
    if (menu_.presentation().screen != MenuScreen::Closed ||
        phase_ != PresentationPhase::Presenting) {
        return menu_route();
    }
    return {level.input_context()};
}
void Application::present_menu(MenuUpdate update) {
    endpoint_.present_menu(menu_.presentation(), std::move(update));
}
auto Application::handle_action(host::PlayerAction action, LevelControls& level) -> LoopResult {
    auto const& menu{menu_.presentation()};
    using enum host::PlayerAction;
    switch (action) {
        case OpenPause:
            if (menu.screen != MenuScreen::Closed ||
                level.simulation.state() == sim::LevelState::Stopped) {
                return LoopControl::Continue;
            }
            menu_.open(MenuScreen::Pause);
            level.set_simulation_mode(levels::LaunchMode::Paused);
            endpoint_.present_menu(menu);
            endpoint_.send(host::NativeMessageKind::OpenPause);
            break;
        case RequestResume:
            if (menu.screen == MenuScreen::Pause && !menu.navigation_blocked()) {
                return choose_pause(host::PauseMenuItem::Resume);
            }
            break;
        case BenchmarkNext:
            level.benchmark_action = level.benchmark_action == host::BenchmarkAction::End
                                       ? host::BenchmarkAction::ToggleSimulation
                                       : host::BenchmarkAction::End;
            endpoint_.select_benchmark(level.benchmark_action);
            break;
        case BenchmarkActivate:
            return handle_action(level.benchmark_action == host::BenchmarkAction::End
                                     ? EndBenchmark
                                     : ToggleBenchmark,
                                 level);
        case ToggleBenchmark:
            level.set_simulation_mode(level.simulation.requested_state() == sim::LevelState::Running
                                          ? levels::LaunchMode::Paused
                                          : levels::LaunchMode::Running);
            break;
        case EndBenchmark:
            return MainMenuRequest{};
    }
    return LoopControl::Continue;
}
auto Application::choose_pause(host::PauseMenuItem item) -> LoopResult {
    auto const& menu{menu_.presentation()};
    if (item != menu_.pause_item() && !menu_.request_leave(item)) {
        present_menu({menu.focus, MenuOperation::Focus});
        return LoopControl::Continue;
    }
    using enum host::PauseMenuItem;
    switch (item) {
        case Resume:
            return LoopControl::Resume;
        case Controls:
        case Audio:
            menu_.select_page(item == Audio ? MainMenuItem::Audio : MainMenuItem::Controls);
            present_menu(menu_.select(menu_.primary_target(settings_.view())));
            break;
        case LevelSelect:
            return MainMenuRequest{};
        case Quit:
            return LoopControl::Quit;
    }
    return LoopControl::Continue;
}
auto Application::finish_leave(bool accepted) -> LoopResult {
    if (auto update{menu_.finish_leave(accepted)}) {
        return apply_menu(std::move(*update));
    }
    return LoopControl::Continue;
}
auto Application::dispatch_menu_command(InputCommand command) -> LoopResult {
    auto& draft{menu_.settings_draft()};
    switch (command.kind()) {
        case InputCommandKind::Action:
            return LoopControl::Continue;
        case InputCommandKind::Capture:
            draft.capture_binding(command.key());
            present_menu({draft.binding_edit().mapping, MenuOperation::BindingPrompt});
            return LoopControl::Continue;
        case InputCommandKind::Navigation:
            break;
    }

    auto const button{command.button()};
    if (draft.binding_edit().prompt != BindingPrompt::Closed) {
        draft.navigate_binding(button.command, button.repeat);
        present_menu({draft.binding_edit().mapping, MenuOperation::BindingPrompt});
        return LoopControl::Continue;
    }

    auto const& menu{menu_.presentation()};
    if (menu.screen == MenuScreen::Pause &&
        (menu.focus.kind == MenuTarget::Kind::PauseItem || button.command == MenuCommand::Back) &&
        !menu.navigation_blocked()) {
        auto const before{menu.focus};
        if (auto item{menu_.navigate_pause(button.command, button.repeat)}) {
            return choose_pause(*item);
        }
        if (before != menu.focus) {
            present_menu({menu.focus, MenuOperation::Focus});
        }
    } else if (auto update{menu_.navigate(button.command,
                                          button.repeat,
                                          settings_.view(),
                                          window_.supported_resolutions())}) {
        return apply_menu(std::move(*update));
    }
    return LoopControl::Continue;
}
auto Application::dispatch_level_command(InputCommand command, LevelControls& level) -> LoopResult {
    auto const action{command.kind() == InputCommandKind::Action};
    if (action && phase_ != PresentationPhase::Presenting) {
        return LoopControl::Continue;
    }

    auto next{action ? handle_action(command.action(), level) : dispatch_menu_command(command)};
    apply_level_resume(next, level);
    return next;
}
auto Application::process_input(Turn& turn, auto current_route, auto dispatch) -> LoopResult {
    if (turn.input_processed) {
        return LoopControl::Continue;
    }
    turn.input_processed = true;
    auto const now{std::chrono::steady_clock::now()};
    auto const seconds{std::min(
        0.1, std::chrono::duration<double>{now - std::exchange(turn.previous_input, now)}.count())};
    if (menu_.presentation().transaction == SettingsTransaction::ConfirmDisplay &&
        now >= menu_.presentation().display_deadline) {
        revert_display(host::ViewportOperation::Revert);
    }

    auto const window{input_.poll()};
    window_.queue_activations(endpoint_);
    if (window.close_requested) {
        return LoopControl::Quit;
    }
    if (window.keyboard_changed) {
        endpoint_.present_keyboard(input_.keyboard());
    }
    if (window.display_changed) {
        if (auto result{window_.refresh_resolutions()}; !result) {
            return std::unexpected{std::move(result.error())};
        }
        publish_settings();
    }
    if (window.viewport_changed) {
        if (auto result{window_.synchronize_resize(settings_, endpoint_)}; !result) {
            return std::unexpected{std::move(result.error())};
        }
        publish_settings();
    }

    LoopResult result{LoopControl::Continue};
    auto const consume_commands = [&] {
        for (std::size_t i{}; i < input_.commands().size(); ++i) {
            collect_result(result, dispatch(input_.commands()[i]));
        }
        input_.clear_commands();
    };

    for (;;) {
        input_.synchronize(current_route(), menu_.input_mode());
        if (!input_.commands().empty()) {
            consume_commands();
            if (!is_control(result, LoopControl::Continue)) {
                return result;
            }
            continue;
        }
        if (!input_.has_pending_events()) {
            break;
        }
        auto const awaiting_slate{input_.map_pending_events()};
        consume_commands();
        if (!is_control(result, LoopControl::Continue)) {
            return result;
        }
        if (awaiting_slate) {
            break;
        }
    }
    if (!input_.has_pending_events()) {
        input_.repeat_navigation(seconds);
    }
    consume_commands();
    input_.publish_viewer_step(seconds);
    if (current_route().context == InputContext::Gameplay) {
        endpoint_.present_steering(input_.steering());
    }
    return result;
}

auto Application::apply_menu(MenuUpdate update) -> LoopResult {
    auto const& menu{menu_.presentation()};
    if (update.operation != MenuOperation::Activate) {
        present_menu(std::move(update));
        return LoopControl::Continue;
    }
    auto const& target{update.target};
    if (target.kind == MenuTarget::Kind::PauseItem) {
        return choose_pause(target.pause_item());
    }
    if (target.kind == MenuTarget::Kind::Page && target.page() == MainMenuItem::Quit) {
        return LoopControl::Quit;
    }
    if (target.kind == MenuTarget::Kind::Profile || target.kind == MenuTarget::Kind::Outcome) {
        publish_profiles();
    }
    if (target.kind != MenuTarget::Kind::Control) {
        present_menu(std::move(update));
        return LoopControl::Continue;
    }
    using enum MenuControl;
    switch (target.control()) {
        case ReturnToLevels:
            return MainMenuRequest{};
        case Launch: {
            auto const entry{
                std::ranges::find_if(available_levels_, [&menu](auto const& candidate) {
                    return candidate.definition.metadata().id.value == menu.selected_level;
                })};
            auto const options{menu.launch_options()};
            if (!options) {
                return LoopControl::Continue;
            }
            if (entry == available_levels_.end()) {
                return MainMenuRequest{"The selected level is no longer available."};
            }
            LaunchRequest request{std::move(*entry), *options};
            available_levels_.clear();
            return request;
        }
        case Save:
        case Apply:
        case KeepDisplay:
            return apply_preferences();
        case RevertDisplay:
            revert_display(host::ViewportOperation::Revert);
            return LoopControl::Continue;
        case Stay:
        case Discard: {
            bool const discard{target.control() == Discard};
            menu_.set_transaction(SettingsTransaction::Editing);
            if (discard) {
                menu_.settings_draft().cancel();
            }
            present_menu({menu.focus, MenuOperation::Focus});
            return finish_leave(discard);
        }
        case ConfirmCreate:
        case ActivateProfile:
        case RefreshProfiles:
        case ResetProfile:
            profile_action(target.control());
            return LoopControl::Continue;
        default:
            present_menu(std::move(update));
            break;
    }
    return LoopControl::Continue;
}

/* **************************************** */
// Preferences and display confirmation
/* **************************************** */
auto Application::apply_preferences() -> LoopResult {
    auto& draft{menu_.settings_draft()};
    auto const& menu{menu_.presentation()};
    auto const category{settings_category(menu.page)};
    if (!category || menu.transaction == SettingsTransaction::Saving || !draft.is_dirty()) {
        return LoopControl::Continue;
    }
    auto const& values{draft.pending()};
    auto const& applied{draft.applied()};
    if (menu.transaction != SettingsTransaction::ConfirmDisplay &&
        *category == GameSettingCategory::Video &&
        (values.video.window_mode != applied.video.window_mode ||
         values.video.resolution != applied.video.resolution)) {
        auto result{
            window_.preview({values.video.window_mode, values.video.resolution}, endpoint_)};
        if (!result) {
            endpoint_.show_error(result.error());
            menu_.finish_leave(false);
            if (window_.has_preview()) {
                revert_display(host::ViewportOperation::Rollback);
            }
        } else {
            menu_.set_transaction(SettingsTransaction::Saving);
        }
        present_menu({menu.focus, MenuOperation::Focus});
        return LoopControl::Continue;
    }
    menu_.set_transaction(SettingsTransaction::Saving);
    endpoint_.present_menu(menu);
    if (*category == GameSettingCategory::Video || *category == GameSettingCategory::Audio) {
        endpoint_.apply_settings({host::PreferenceOperation::Save, *category, values});
        return LoopControl::Continue;
    }
    return finish_preferences({host::PreferenceOperation::Save, *category, {}});
}
void Application::revert_display(host::ViewportOperation operation) {
    auto result{window_.revert_preview(endpoint_, operation)};
    if (result) {
        menu_.set_transaction(SettingsTransaction::Saving);
    } else {
        endpoint_.show_error(result.error());
        menu_.set_transaction(SettingsTransaction::ConfirmDisplay);
        menu_.restart_display_deadline();
    }
    present_menu({menu_.presentation().focus, MenuOperation::RefreshSettings});
}
auto Application::finish_viewport(host::ViewportResult result) -> LoopResult {
    using enum host::ViewportOperation;
    constexpr auto mismatch{"Slate or Unreal viewport differs from the host client area"};
    switch (result.operation) {
        case Show:
        case Resize:
            if (!result.synchronized) {
                return std::unexpected{mismatch};
            }
            break;
        case Preview:
            if (!result.synchronized) {
                endpoint_.show_error(mismatch);
                menu_.finish_leave(false);
                revert_display(host::ViewportOperation::Rollback);
                break;
            }
            menu_.restart_display_deadline();
            menu_.set_transaction(SettingsTransaction::ConfirmDisplay);
            present_menu({menu_.presentation().focus, MenuOperation::Focus});
            break;
        case Revert:
        case Rollback:
            if (result.synchronized) {
                window_.finish_revert();
                if (result.operation == Revert) {
                    menu_.settings_draft().cancel();
                }
                menu_.set_transaction(SettingsTransaction::Editing);
                menu_.finish_leave(false);
            } else {
                endpoint_.show_error(mismatch);
                menu_.set_transaction(SettingsTransaction::ConfirmDisplay);
                menu_.restart_display_deadline();
            }
            present_menu({menu_.presentation().focus, MenuOperation::RefreshSettings});
            break;
    }
    return LoopControl::Continue;
}
auto Application::finish_preferences(host::SettingsAppliedView reply) -> LoopResult {
    auto& draft{menu_.settings_draft()};
    if (reply.operation == host::PreferenceOperation::Startup) {
        if (!reply.error.empty()) {
            return std::unexpected{std::string{reply.error}};
        }
        return LoopControl::Continue;
    }
    if (reply.operation == host::PreferenceOperation::Restore) {
        if (!reply.error.empty()) {
            endpoint_.show_error(std::string{reply.error});
        }
        return LoopControl::Continue;
    }
    auto const category{reply.category};
    auto const& values{draft.pending()};
    auto const& original{draft.applied()};
    ApplicationResult result;
    if (!reply.error.empty()) {
        result = std::unexpected{std::string{reply.error}};
    }
    if (result && category == GameSettingCategory::Video) {
        result = window_.verify_preview();
    }
    if (result) {
        result = settings_.save_category(category, values, original);
    }
    menu_.set_transaction(SettingsTransaction::Editing);
    if (!result) {
        if (category == GameSettingCategory::Video && window_.has_preview()) {
            revert_display(host::ViewportOperation::Rollback);
        }
        if (category == GameSettingCategory::Video || category == GameSettingCategory::Audio) {
            endpoint_.apply_settings({host::PreferenceOperation::Restore, category, original});
        }
        endpoint_.show_error(result.error());
    } else {
        switch (category) {
            case GameSettingCategory::Video:
                settings_.apply(values.video);
                window_.keep_preview(settings_);
                break;
            case GameSettingCategory::Audio:
                settings_.apply(values.audio);
                break;
            case GameSettingCategory::Controls:
                settings_.apply(values.controls);
                input_.refresh_bindings();
                break;
            default:
                break;
        }
        publish_settings();
        draft.begin(settings_.view().applied_values, settings_.view().defaults);
    }
    present_menu({menu_.presentation().focus, MenuOperation::RefreshSettings});
    return finish_leave(bool(result));
}
void Application::publish_settings() {
    endpoint_.present_settings({settings_.view(), window_.supported_resolutions()});
}

/* **************************************** */
// Profiles
/* **************************************** */
void Application::profile_action(MenuControl action) {
    using Result = profiles::CreateProfileResult;
    auto result{Result::succeeded};
    switch (action) {
        case MenuControl::ConfirmCreate:
            result = profiles_.create_profile(menu_.profile_display_name()).result;
            if (result == Result::succeeded) {
                menu_.select_profile_page(ProfilePage::Browse);
            }
            endpoint_.profile_result(result);
            break;
        case MenuControl::ActivateProfile:
            if (!profiles_.activate_profile(menu_.presentation().selected_profile_id)) {
                result = Result::persistence_failed;
            }
            break;
        case MenuControl::ResetProfile:
#if IOJ_SHIPPING
            return;
#else
            if (!profiles_.reset_test_profile(profiles::sample_profile_records())) {
                result = Result::persistence_failed;
            }
            break;
#endif
        case MenuControl::RefreshProfiles:
            break;
        default:
            std::unreachable();
    }
    if (result == Result::succeeded) {
        profile_browser_.refresh(profiles_);
        if (action != MenuControl::RefreshProfiles) {
            menu_.select_profile(profile_browser_.active_profile_id());
        }
    } else if (result == Result::persistence_failed) {
        std::println(stderr, "Profile operation failed");
    }
    publish_profiles();
}
void Application::open_main_menu(std::string error) {
    menu_.open(MenuScreen::Main, !menu_.presentation().selected_level.empty());
    endpoint_.present_menu(menu_.presentation());
    phase_ = PresentationPhase::Returning;
    endpoint_.open_menu(std::move(error));
}

/* **************************************** */
// Game loop
/* **************************************** */
auto Application::tick(Turn& turn, LevelControls* level) -> LoopResult {
    turn.input_processed = false;
    auto engine{tick_engine(endpoint_, turn.incoming)};
    LoopResult result{LoopControl::Continue};
    if (!engine) {
        result = std::unexpected{std::move(engine.error())};
    }
    return consume_replies(turn.incoming, level, std::move(result));
}
auto Application::play(std::filesystem::path const& level_path, host::UnrealMessages& incoming)
    -> ApplicationResult {
    memory::BumpResource arena{memory::BumpResource::default_capacity_bytes,
                               *sbx::memory::mimalloc_resource()};
    Turn turn{incoming};
    auto next{consume_replies(incoming, nullptr, LoopControl::Continue)};
    if (!next || is_control(next, LoopControl::Quit)) {
        return stopped_result(std::move(next));
    }
    if (phase_ != PresentationPhase::MainMenu) {
        return std::unexpected{"Unreal did not initialize a playable world. See the game log."};
    }

    for (auto category : {GameSettingCategory::Video, GameSettingCategory::Audio}) {
        endpoint_.apply_settings(
            {host::PreferenceOperation::Startup, category, settings_.view().applied_values});
    }
    if (settings_.launch_display_mode() != LaunchDisplayMode::Headless) {
        if (auto result{window_.show(settings_, endpoint_)}; !result) {
            return result;
        }
        publish_settings();
    }
    window_.queue_activations(endpoint_);
    collect_result(next, tick(turn));
    if (!next || is_control(next, LoopControl::Quit)) {
        return stopped_result(std::move(next));
    }

    bool direct_launch{!level_path.empty()};
    if (direct_launch) {
        auto definition{
            levels::authoring::DefinitionReader::for_level(level_path).read_level_file(level_path)};
        if (!definition) {
            return ApplicationResult{std::unexpect, levels::format_diagnostics(definition.error())};
        }
        levels::LaunchOptions options;
        options.control_context = definition->camera() ? levels::ControlContext::Observer
                                                       : levels::ControlContext::Player;
        next = LaunchRequest{{std::move(*definition), level_path}, options};
    }

    while (next) {
        if (auto* launch{std::get_if<LaunchRequest>(&*next)}) {
            available_levels_.clear();
            next = run_level(*launch, arena, turn, direct_launch);
            direct_launch = false;
            continue;
        }

        if (auto* menu{std::get_if<MainMenuRequest>(&*next)}) {
            if (run_mode_ == RunMode::ExitWhenReady) {
                auto error{menu->error.empty() ? std::string{"Level startup was cancelled"}
                                               : menu->error};
                open_main_menu(std::move(menu->error));
                return std::unexpected{std::move(error)};
            }
            open_main_menu(std::move(menu->error));
        } else if (!is_control(next, LoopControl::Continue) &&
                   !is_control(next, LoopControl::Completed)) {
            break;
        }

        next = run_menu(turn);
    }
    return stopped_result(std::move(next));
}
auto Application::run_menu(Turn& turn) -> LoopResult {
    for (;;) {
        auto input{process_input(
            turn,
            [this] { return menu_route(); },
            [this](InputCommand command) { return dispatch_menu_command(command); })};
        if (!is_control(input, LoopControl::Continue)) {
            return input;
        }
        if (run_mode_ == RunMode::ExitWhenReady && phase_ == PresentationPhase::MainMenu) {
            std::println("Ready: MainMenu");
            return LoopControl::Ready;
        }

        window_.queue_activations(endpoint_);
        auto replies{tick(turn)};
        if (!is_control(replies, LoopControl::Continue)) {
            return replies;
        }
    }
}

/* **************************************** */
// Catalog and profiles
/* **************************************** */
void Application::publish_catalog() {
    auto const& scripts_directory{scripts_directory_};
    available_levels_.clear();
    auto loaded{
        levels::authoring::DefinitionReader{}.read_root_file(scripts_directory / "catalog.scm")};
    auto const directory{path_to_utf8(scripts_directory)};
    if (!loaded) {
        menu_.clear_catalog();
        auto const error{levels::format_diagnostics(loaded.error())};
        endpoint_.present_catalog({directory, error, {}, {}});
        return;
    }

    auto rows{bridge::make_catalog_rows(
        *loaded, profiles_.active_records(), settings_.application().unlock_all_levels)};
    std::vector<CatalogControl> entries;
    auto append = [&](presentation::LevelListing const& row) {
        auto const& id{row.metadata ? row.metadata->id.value : row.path};
        entries.push_back({id, row.category, row.unlocked});
    };
    for (auto const& campaign : rows.campaigns) {
        for (auto const& id : campaign.level_ids) {
            auto const it{std::ranges::find_if(rows.levels, [&](auto const& row) {
                return row.metadata && row.metadata->id == id;
            })};
            if (it != rows.levels.end()) {
                append(*it);
            }
        }
    }
    for (auto const& row : rows.levels) {
        if (!row.metadata ||
            !std::ranges::contains(entries, row.metadata->id.value, &CatalogControl::id)) {
            append(row);
        }
    }
    menu_.replace_catalog(std::move(entries), settings_.view());
    endpoint_.present_menu(menu_.presentation());

    available_levels_.reserve(
        std::ranges::count(rows.levels, true, &presentation::LevelListing::unlocked));
    auto const level_count{loaded->levels.size()};
    assert(rows.levels.size() == level_count);
    for (std::size_t i{}; i < level_count; ++i) {
        if (rows.levels[i].unlocked) {
            auto& entry{loaded->levels[i]};
            available_levels_.emplace_back(std::move(*entry.definition),
                                           std::move(entry.source_path));
        }
    }
    rows.directory = directory;
    endpoint_.present_catalog(std::move(rows));
}

void Application::publish_profiles() {
    auto const& menu{menu_.presentation()};
    std::vector<std::string> profile_ids;
    for (auto const& profile : profile_browser_.summaries()) {
        profile_ids.push_back(profile.profile_id);
    }
    menu_.replace_profiles(std::move(profile_ids), profile_browser_.active_profile_id());
    if (!menu.selected_profile_id.empty()) {
        profile_browser_.load_profile_report(profiles_, menu.selected_profile_id);
    }
    presentation::ProfilePresentation view{
        std::string{profile_browser_.active_profile_id()},
        std::vector(std::from_range, profile_browser_.summaries()),
        {}};
    if (auto const* report{profile_browser_.loaded_profile_report()}) {
        view.report = *report;
    }
    std::vector<std::string> outcome_ids;
    if (view.report && view.report->profile_id == menu.selected_profile_id) {
        for (auto const& row : view.report->outcomes) {
            outcome_ids.push_back(row.outcome_id);
        }
    }
    menu_.replace_outcomes(std::move(outcome_ids));
    endpoint_.present_menu(menu);
    endpoint_.present_profiles(std::move(view));
}

/* **************************************** */
// Level lifecycle
/* **************************************** */
auto Application::run_level(LaunchRequest& request,
                            memory::BumpResource& arena,
                            Turn& turn,
                            bool direct_launch) -> LoopResult {
    auto const launch_failure = [direct_launch](std::string error) -> LoopResult {
        if (direct_launch) {
            return std::unexpected{std::move(error)};
        }
        return MainMenuRequest{std::move(error)};
    };
    auto& options{request.options};
    if (settings_.application().start_levels_paused) {
        options.launch_mode = levels::LaunchMode::Paused;
    }

    sim::LevelRunTiming const timing{
        .time_scale = PositiveFinite<double>::make(options.requested_time_scale.get()),
        .duration = options.simulated_duration_seconds.transform(
            [](auto value) { return Duration::make(value); }),
    };
    auto built{sim::make_level_simulation_init_data(request.level.definition, {}, timing)};
    if (!built) {
        std::string errors;
        for (auto const& message : built.error()) {
            errors.append(message).push_back('\n');
        }

        return launch_failure(std::move(errors));
    }

    memory::BumpResourceScope const scope{arena};
    bool constructed{};
    try {
        sim::LevelSim simulation{std::move(*built), arena};
        constructed = true;
        auto const context{options.presentation_mode == levels::PresentationMode::SimulationOnly
                               ? levels::ControlContext::Benchmark
                               : options.control_context};
        LevelControls level{simulation, context, options.launch_mode};
        LoopResult result;
        try {
            result = play_level(request, level, turn);
        } catch (...) {
            endpoint_.clear();
            finish_level(simulation, false);
            throw;
        }
        if (result && std::holds_alternative<MainMenuRequest>(*result)) {
            menu_.remember_level(simulation.level_metadata().id.value);
        }
        finish_level(simulation, is_control(result, LoopControl::Completed));
        return result;
    } catch (std::exception const& error) {
        if (constructed) {
            throw;
        }
        return launch_failure(error.what());
    }
}
auto Application::play_level(LaunchRequest const& request, LevelControls& level, Turn& turn)
    -> LoopResult {
    menu_.open(MenuScreen::Closed);
    endpoint_.present_menu(menu_.presentation());
    phase_ = PresentationPhase::AwaitingWorld;
    endpoint_.send(host::NativeMessageKind::OpenLevel);

    auto const deadline{std::chrono::steady_clock::now() + std::chrono::minutes{2}};
    auto& simulation{level.simulation};
    for (;;) {
        auto input{process_input(
            turn,
            [&] { return level_route(level); },
            [&](InputCommand command) { return dispatch_level_command(command, level); })};
        if (!is_control(input, LoopControl::Continue)) {
            return input;
        }
        if (run_mode_ == RunMode::ExitWhenReady) {
            if (phase_ == PresentationPhase::Presenting) {
                std::println("Ready: {}", path_to_utf8(request.level.source_path));
                return LoopControl::Ready;
            }
            if (std::chrono::steady_clock::now() >= deadline) {
                return std::unexpected{"Timed out waiting for level readiness. See the game log."};
            }
        }

        window_.queue_activations(endpoint_);
        bool const presenting_frame{phase_ == PresentationPhase::Presenting};
        LoopResult replies;
        if (phase_ == PresentationPhase::Initializing) {
            auto const source_path{path_to_utf8(request.level.source_path)};
            auto const setup{bridge::make_level_presentation_setup(
                request.level.definition, source_path, request.options)};
            endpoint_.initialize_level(
                {bridge::level_init(setup, simulation), bridge::level_frame(simulation)});
            replies = tick(turn, &level);
        } else {
            if (presenting_frame) {
                simulation.append_player_input(input_.ship_input());
                auto const now{std::chrono::steady_clock::now()};
                auto const seconds{std::min(
                    0.1,
                    std::chrono::duration<double>{now - std::exchange(level.previous_frame, now)}
                        .count())};
                simulation.advance(seconds);
                auto const frame{bridge::level_frame(simulation)};
                auto const visual_seconds{simulation.state() == sim::LevelState::Running ||
                                                  !frame.events.ticks.empty()
                                              ? seconds
                                              : 0.0};
                endpoint_.present_frame({visual_seconds, frame});
            }
            replies = tick(turn, &level);
        }

        if (!is_control(replies, LoopControl::Continue)) {
            return replies;
        }
        if (presenting_frame && simulation.state() == sim::LevelState::Stopped) {
            return LoopControl::Completed;
        }
    }
}
void Application::finish_level(sim::LevelSim& simulation, bool show_results) {
    auto const reason{show_results ? sim::RunEndReason::LevelCompleted
                                   : sim::RunEndReason::WorldEnd};
    auto const result{simulation.stop_run(reason)};
    auto const completed{bridge::completed_level(simulation, result)};
    auto const score{profiles::make_level_score(completed, profiles::current_timestamp())};
    profiles::RecordSaveResult saved{};
    if (score) {
        saved = profiles_.append_score_record(*score);
        if (saved.persisted) {
            profile_browser_.refresh(profiles_);
            publish_profiles();
        } else {
            std::println(stderr, "Failed to save the score for {}", completed.metadata.id.value);
        }
    }

    if (phase_ == PresentationPhase::Presenting) {
        phase_ = PresentationPhase::Released;
        if (show_results) {
            menu_.open(MenuScreen::Completion);
        }
        endpoint_.present_menu(menu_.presentation());
        endpoint_.finish_level({completed, score.has_value(), saved.new_best_time, show_results});
    }
}
}
