#include "player/application.h"

#include "player/engine.h"
#include "player/input/input_system.h"
#include "player/loaded_level.h"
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

#include <algorithm>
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
#include <span>
#include <string>
#include <utility>

namespace ioj {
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
    auto const capabilities{query_system_capabilities()};
    endpoint_.present_capabilities(capabilities);
    endpoint_.present_keyboard(input_.keyboard());
    endpoint_.present_menu(menu_.presentation());
    publish_settings();
    endpoint_.publish();
    if (auto result{start_engine(window_, engine_command_line, settings_.launch_display_mode())};
        !result) {
        return result;
    }

    ApplicationResult play_result;
    try {
        play_result = play(level_path);
    } catch (std::exception const& error) {
        play_result = std::unexpected{std::string{error.what()}};
    } catch (...) {
        play_result = std::unexpected{"Unexpected exception while running the game"};
    }

    try {
        unload_level(sim::RunEndReason::WorldEnd, false);
        if (auto cleanup{consume_replies()}; !cleanup && play_result) {
            play_result = std::unexpected{std::move(cleanup.error())};
        }
    } catch (...) {
        if (auto shutdown{shutdown_engine(window_)}; !shutdown) {
            std::println(
                stderr, "Engine shutdown failed during level cleanup: {}", shutdown.error());
        }

        throw;
    }

    auto shutdown_result{shutdown_engine(window_)};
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
void Application::collect_result(LoopResult& batch, LoopResult next) {
    if (!next || (batch && next == LoopControl::Quit)) {
        batch = std::move(next);
    }
}
auto Application::stopped_result(LoopResult result) const -> ApplicationResult {
    if (!result) {
        return std::unexpected{std::move(result.error())};
    }
    if (run_mode_ == RunMode::ExitWhenReady) {
        return std::unexpected{"Engine exited before readiness"};
    }
    return {};
}
auto Application::consume_replies() -> LoopResult {
    LoopResult result{LoopControl::Continue};
    auto const& menu{menu_.presentation()};
    // Publishing a borrowed frame or catalog can append replies and renew these spans.
    auto const& incoming{endpoint_.publish()};
    for (std::size_t cursor{}; cursor < incoming.order.size(); ++cursor) {
        auto const [kind, index]{incoming.order[cursor]};
        using enum host::UnrealMessageKind;
        switch (kind) {
            case MainMenuReady:
                if (phase_ == PresentationPhase::Starting ||
                    phase_ == PresentationPhase::Returning) {
                    phase_ = PresentationPhase::MainMenu;
                }
                break;
            case MainMenuFailed:
                result =
                    std::unexpected{"Unreal could not initialize the main menu. See the game log."};
                break;
            case LevelWorldReady:
                if (phase_ == PresentationPhase::AwaitingWorld) {
                    auto& level{*storage_.get()};
                    phase_ = PresentationPhase::Initializing;
                    endpoint_.initialize_level(
                        {bridge::level_init(*level.presentation_setup, level.simulation),
                         bridge::level_frame(level.simulation)});
                }
                break;
            case LevelWorldReleased:
                if (phase_ == PresentationPhase::Initializing ||
                    phase_ == PresentationPhase::Presenting) {
                    phase_ = PresentationPhase::Released;
                    collect_result(result, return_to_menu("Level world was released unexpectedly"));
                }
                break;
            case ExitRequested:
                collect_result(result, LoopControl::Quit);
                break;
            case CriticalError:
                result = std::unexpected{"Unreal reported a critical error"};
                break;
            case Hit:
                if (auto update{menu_.activate(
                        incoming.hits[index].copy(), settings_.view(), window_.supported_resolutions())}) {
                    collect_result(result, apply_menu(std::move(*update)));
                }
                break;
            case Action:
                collect_result(result, handle_action(incoming.actions[index]));
                break;
            case PauseInteraction: {
                auto const event{incoming.pause_events[index]};
                if (menu.screen != MenuScreen::Pause) {
                    break;
                }
                switch (event.kind) {
                    case host::PauseWidgetEventKind::Activate:
                        if (!menu.navigation_blocked()) {
                            collect_result(result, choose_pause(event.item));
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
                if (auto* level{storage_.get()}; level && phase_ == PresentationPhase::Presenting &&
                                                 menu.screen != MenuScreen::Pause) {
                    level->set_simulation_mode(incoming.simulation_modes[index]);
                }
                break;
            case Applied:
                collect_result(result, finish_preferences(incoming.settings_results[index]));
                break;
            case LevelInitialized: {
                auto* level{storage_.get()};
                if (!level || (phase_ != PresentationPhase::Initializing &&
                               phase_ != PresentationPhase::AwaitingWorld)) {
                    break;
                }
                auto const& error{incoming.level_results[index]};
                auto const mode{level->presentation_setup->launch_mode};
                level->presentation_setup.reset();
                if (!error.empty()) {
                    collect_result(result, return_to_menu(std::string{error}));
                    break;
                }
                phase_ = PresentationPhase::Presenting;
                if (mode == levels::LaunchMode::Running) {
                    level->set_simulation_mode(mode);
                } else if (level->control_context == levels::ControlContext::Player ||
                           level->control_context == levels::ControlContext::Observer) {
                    collect_result(result, handle_action(host::PlayerAction::OpenPause));
                }
                level->previous_frame = std::chrono::steady_clock::now();
                break;
            }
            case PausePresentationFailed:
                result = std::unexpected{"Could not present the pause menu. See the game log."};
                break;
        }
        if (endpoint_.size() != 0) {
            endpoint_.publish();
        }
    }
    endpoint_.release_replies();
    return result;
}

/* **************************************** */
// Input and menu navigation
/* **************************************** */
auto Application::route() const -> InputRoute {
    auto const& menu{menu_.presentation()};
    if (menu.screen != MenuScreen::Closed || phase_ != PresentationPhase::Presenting) {
        return {InputContext::Menu, menu.screen == MenuScreen::Pause && !menu.navigation_blocked()};
    }
    return {storage_.get()->input_context()};
}
void Application::present_menu(MenuUpdate update) {
    endpoint_.present_menu(menu_.presentation(), std::move(update));
}
auto Application::handle_action(host::PlayerAction action) -> LoopResult {
    auto const& menu{menu_.presentation()};
    auto* level{storage_.get()};
    if (!level || phase_ != PresentationPhase::Presenting) {
        return LoopControl::Continue;
    }
    using enum host::PlayerAction;
    switch (action) {
        case OpenPause:
            if (menu.screen != MenuScreen::Closed ||
                level->simulation.state() == sim::LevelState::Stopped) {
                return LoopControl::Continue;
            }
            menu_.open(MenuScreen::Pause);
            level->set_simulation_mode(levels::LaunchMode::Paused);
            endpoint_.present_menu(menu);
            endpoint_.send(host::NativeMessageKind::OpenPause);
            break;
        case RequestResume:
            if (menu.screen == MenuScreen::Pause && !menu.navigation_blocked()) {
                return choose_pause(host::PauseMenuItem::Resume);
            }
            break;
        case BenchmarkNext:
            level->benchmark_action = level->benchmark_action == host::BenchmarkAction::End
                                        ? host::BenchmarkAction::ToggleSimulation
                                        : host::BenchmarkAction::End;
            endpoint_.select_benchmark(level->benchmark_action);
            break;
        case BenchmarkActivate:
            return handle_action(level->benchmark_action == host::BenchmarkAction::End
                                     ? EndBenchmark
                                     : ToggleBenchmark);
        case ToggleBenchmark:
            level->set_simulation_mode(level->simulation.requested_state() ==
                                               sim::LevelState::Running
                                           ? levels::LaunchMode::Paused
                                           : levels::LaunchMode::Running);
            break;
        case EndBenchmark:
            return return_to_menu();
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
            menu_.open(MenuScreen::Closed);
            storage_.get()->set_simulation_mode(levels::LaunchMode::Running);
            endpoint_.present_menu(menu);
            endpoint_.send(host::NativeMessageKind::ClosePause);
            break;
        case Controls:
        case Audio:
            menu_.select_page(item == Audio ? MainMenuItem::Audio : MainMenuItem::Controls);
            present_menu(menu_.select(menu_.primary_target(settings_.view())));
            break;
        case LevelSelect:
            return return_to_menu();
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
auto Application::consume_commands() -> LoopResult {
    LoopResult result{LoopControl::Continue};
    auto& draft{menu_.settings_draft()};
    auto const& menu{menu_.presentation()};
    for (std::size_t i{}; i < input_.commands().size(); ++i) {
        auto const command{input_.commands()[i]};
        switch (command.kind) {
            case InputCommand::Kind::Action:
                collect_result(result, handle_action(command.action));
                break;
            case InputCommand::Kind::Capture:
                draft.capture_binding(command.key);
                present_menu({draft.binding_edit().mapping, MenuOperation::BindingPrompt});
                break;
            case InputCommand::Kind::Navigation: {
                auto const button{command.button};
                if (draft.binding_edit().prompt != BindingPrompt::Closed) {
                    draft.navigate_binding(button.command, button.repeat);
                    present_menu({draft.binding_edit().mapping, MenuOperation::BindingPrompt});
                } else if (menu.screen == MenuScreen::Pause &&
                           (menu.focus.kind == MenuTarget::Kind::PauseItem ||
                            button.command == MenuCommand::Back) &&
                           !menu.navigation_blocked()) {
                    auto const before{menu.focus};
                    if (auto item{menu_.navigate_pause(button.command, button.repeat)}) {
                        collect_result(result, choose_pause(*item));
                    } else if (before != menu.focus) {
                        present_menu({menu.focus, MenuOperation::Focus});
                    }
                } else if (auto update{menu_.navigate(button.command,
                                                      button.repeat,
                                                      settings_.view(),
                                                      window_.supported_resolutions())}) {
                    collect_result(result, apply_menu(std::move(*update)));
                }
                break;
            }
        }
    }
    input_.clear_commands();
    return result;
}
auto Application::process_input(double seconds) -> LoopResult {
    auto const window{input_.poll()};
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
        if (auto result{window_.synchronize_resize(settings_)}; !result) {
            return std::unexpected{std::move(result.error())};
        }
        publish_settings();
    }
    auto const& events{input_.events()};
    LoopResult result{LoopControl::Continue};
    std::size_t cursor{};
    for (;;) {
        input_.synchronize(route(), menu_.input_mode());
        if (!input_.commands().empty()) {
            collect_result(result, consume_commands());
            continue;
        }
        if (cursor == events.order.size()) {
            break;
        }
        cursor = input_.map_events(events, cursor);
        collect_result(result, consume_commands());
        if (endpoint_.size() != 0) {
            collect_result(result, consume_replies());
        }
        if (result != LoopControl::Continue) {
            return result;
        }
    }
    input_.repeat_navigation(seconds);
    collect_result(result, consume_commands());
    input_.publish_viewer_step(seconds);
    if (route().context == InputContext::Gameplay) {
        endpoint_.present_steering(input_.steering());
    }
    if (endpoint_.size() != 0) {
        collect_result(result, consume_replies());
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
            return return_to_menu();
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
                return return_to_menu("The selected level is no longer available.");
            }
            auto result{
                launch_level(entry->definition, path_to_utf8(entry->source_path), *options)};
            available_levels_.clear();
            if (!result) {
                return return_to_menu(std::move(result.error()));
            }
            return LoopControl::Continue;
        }
        case Save:
        case Apply:
        case KeepDisplay:
            return apply_preferences();
        case RevertDisplay:
            revert_display();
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
        auto result{window_.preview({values.video.window_mode, values.video.resolution})};
        if (!result) {
            endpoint_.show_error(result.error());
            menu_.finish_leave(false);
        } else {
            menu_.restart_display_deadline();
            menu_.set_transaction(SettingsTransaction::ConfirmDisplay);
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
void Application::revert_display() {
    auto result{window_.revert_preview()};
    if (result) {
        menu_.settings_draft().cancel();
        menu_.set_transaction(SettingsTransaction::Editing);
        menu_.finish_leave(false);
    } else {
        endpoint_.show_error(result.error());
        menu_.restart_display_deadline();
    }
    present_menu({menu_.presentation().focus, MenuOperation::RefreshSettings});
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
        if (category == GameSettingCategory::Video) {
            if (auto rollback{window_.revert_preview()}; !rollback) {
                std::format_to(
                    std::back_inserter(result.error()), "; rollback failed: {}", rollback.error());
            }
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
auto Application::return_to_menu(std::string error) -> LoopResult {
    auto const& menu{menu_.presentation()};
    if (auto* level{storage_.get()}) {
        menu_.remember_level(level->simulation.level_metadata().id.value);
    }
    unload_level(sim::RunEndReason::WorldEnd, false);
    menu_.open(MenuScreen::Main, !menu.selected_level.empty());
    endpoint_.present_menu(menu);
    phase_ = PresentationPhase::Returning;
    if (run_mode_ == RunMode::ExitWhenReady) {
        endpoint_.open_menu(error);
        return std::unexpected{error.empty() ? std::string{"Level startup was cancelled"}
                                             : std::move(error)};
    }
    endpoint_.open_menu(std::move(error));
    return LoopControl::Continue;
}

/* **************************************** */
// Game loop
/* **************************************** */
auto Application::play(std::filesystem::path const& level_path) -> ApplicationResult {
    auto const& menu{menu_.presentation()};
    if (auto result{consume_replies()}; result != LoopControl::Continue) {
        return stopped_result(std::move(result));
    }
    if (phase_ != PresentationPhase::MainMenu) {
        return std::unexpected{"Unreal did not initialize a playable world. See the game log."};
    }
    for (auto category : {GameSettingCategory::Video, GameSettingCategory::Audio}) {
        endpoint_.apply_settings(
            {host::PreferenceOperation::Startup, category, settings_.view().applied_values});
    }
    if (auto result{consume_replies()}; result != LoopControl::Continue) {
        return stopped_result(std::move(result));
    }
    if (settings_.launch_display_mode() != LaunchDisplayMode::Headless) {
        if (auto result{window_.show(settings_)}; !result) {
            return result;
        }
        publish_settings();
    }
    if (!level_path.empty()) {
        if (auto result{launch_level(level_path)}; !result) {
            return result;
        }
    }
    auto loop_result{consume_replies()};
    auto previous{std::chrono::steady_clock::now()};
    auto const deadline{previous + std::chrono::minutes{2}};
    while (loop_result == LoopControl::Continue) {
        auto const now{std::chrono::steady_clock::now()};
        if (menu.transaction == SettingsTransaction::ConfirmDisplay &&
            now >= menu.display_deadline) {
            revert_display();
        }
        loop_result = process_input(std::min(
            0.1, std::chrono::duration<double>{now - std::exchange(previous, now)}.count()));
        if (loop_result != LoopControl::Continue) {
            break;
        }
        if (run_mode_ == RunMode::ExitWhenReady) {
            if (level_path.empty()) {
                std::println("Ready: MainMenu");
                return {};
            }
            if (now >= deadline) {
                return std::unexpected{"Timed out waiting for level readiness. See the game log."};
            }
        }
        if (auto result{tick_engine()}; !result) {
            return result;
        }
        loop_result = consume_replies();
        auto* level{storage_.get()};
        if (!level || loop_result != LoopControl::Continue) {
            continue;
        }
        auto& simulation{level->simulation};
        if (phase_ == PresentationPhase::Presenting) {
            if (run_mode_ == RunMode::ExitWhenReady) {
                std::println("Ready: {}", path_to_utf8(level_path));
                return {};
            }
            simulation.append_player_input(input_.ship_input());
            auto const seconds{level->elapsed_seconds()};
            simulation.advance(seconds);
            auto frame{bridge::level_frame(simulation)};
            auto const visual_seconds{simulation.state() == sim::LevelState::Running ||
                                              !frame.events.ticks.empty()
                                          ? seconds
                                          : 0.0};
            endpoint_.present_frame({visual_seconds, frame});
            endpoint_.publish();
        }
        if (auto* current{storage_.get()};
            current && phase_ == PresentationPhase::Presenting &&
            current->simulation.state() == sim::LevelState::Stopped) {
            unload_level(sim::RunEndReason::LevelCompleted, true);
        }
        loop_result = consume_replies();
    }
    return stopped_result(std::move(loop_result));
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
        endpoint_.publish();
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
    for (auto [entry, row] : std::views::zip(loaded->levels, rows.levels)) {
        if (row.unlocked) {
            available_levels_.emplace_back(std::move(*entry.definition),
                                           std::move(entry.source_path));
        }
    }
    rows.directory = directory;
    endpoint_.present_catalog(std::move(rows));
    endpoint_.publish();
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
    endpoint_.publish();
}

/* **************************************** */
// Level lifecycle
/* **************************************** */
auto Application::launch_level(std::filesystem::path const& path) -> ApplicationResult {
    auto definition{levels::authoring::DefinitionReader::for_level(path).read_level_file(path)};
    if (!definition) {
        return ApplicationResult{std::unexpect, levels::format_diagnostics(definition.error())};
    }

    levels::LaunchOptions options;
    options.control_context =
        definition->camera() ? levels::ControlContext::Observer : levels::ControlContext::Player;
    return launch_level(*definition, path_to_utf8(path), options);
}
auto Application::launch_level(levels::LevelDefinition const& definition,
                               std::string source_path,
                               levels::LaunchOptions options) -> ApplicationResult {
    if (settings_.application().start_levels_paused) {
        options.launch_mode = levels::LaunchMode::Paused;
    }

    sim::LevelRunTiming const timing{
        .time_scale = PositiveFinite<double>::make(options.requested_time_scale.get()),
        .duration = options.simulated_duration_seconds.transform(
            [](auto value) { return Duration::make(value); }),
    };
    auto built{sim::make_level_simulation_init_data(definition, {}, timing)};
    if (!built) {
        std::string errors;
        for (auto const& message : built.error()) {
            errors.append(message).push_back('\n');
        }

        return ApplicationResult{std::unexpect, std::move(errors)};
    }

    storage_.load(
        std::move(*built),
        bridge::make_level_presentation_setup(definition, std::move(source_path), options));
    menu_.open(MenuScreen::Closed);
    endpoint_.present_menu(menu_.presentation());
    phase_ = PresentationPhase::AwaitingWorld;
    endpoint_.send(host::NativeMessageKind::OpenLevel);
    return {};
}
void Application::unload_level(sim::RunEndReason reason, bool show_results) {
    auto* const level{storage_.get()};
    if (!level) {
        return;
    }

    auto const result{level->simulation.stop_run(reason)};
    auto const completed{bridge::completed_level(level->simulation, result)};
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
        endpoint_.publish();
    }

    storage_.unload();
}
}
