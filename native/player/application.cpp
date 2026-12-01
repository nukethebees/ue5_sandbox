#include "player/application.h"

#include "player/application_errors.h"
#include "player/application_work.h"
#include "player/engine.h"
#include "player/input/input_system.h"
#include "player/level_controls.h"
#include "player/run_mode.h"
#include "player/startup_timings.h"
#include "player/window.h"
#include <ioj/bridge/completed_level.h>
#include <ioj/bridge/level_catalog.h>
#include <ioj/bridge/level_frame.h>
#include <ioj/expected.h>
#include <ioj/files.h>
#include <ioj/input/input_command.h>
#include <ioj/levels/authoring/definition_reader.h>
#include <ioj/memory/bump_resource.h>
#include <ioj/menu/menu_destination.h>
#include <ioj/menu/player_menu.h>
#include <ioj/presentation/level_catalog.h>
#include <ioj/presentation/profile_view.h>
#include <ioj/profiles/level_score.h>
#include <ioj/profiles/sample_profile_records.h>
#include <ioj/sim/levels/level_result.h>
#include <ioj/sim/levels/level_sim.h>
#include <ioj/sim/levels/level_sim_init_data.h>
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
#include <optional>
#include <print>
#include <ranges>
#include <string>
#include <utility>

namespace ioj {
struct Application::ActiveLevel {
    ActiveLevel(memory::BumpResource& arena,
                LaunchRequest&& launch,
                sim::LevelSimInitData&& data,
                std::optional<sim::LevelResult>& tick_zero_end_result)
        : scope{arena}
        , source{std::move(launch.level)}
        , source_path_utf8{path_to_utf8(source.source_path)}
        , options{std::move(launch.options)}
        , simulation{std::move(data), arena, &tick_zero_end_result}
        , controls{simulation,
                   options.presentation_mode == levels::PresentationMode::SimulationOnly
                       ? levels::ControlContext::Benchmark
                       : options.control_context,
                   options.launch_mode} {}

    memory::BumpResourceScope scope;
    AvailableLevel source;
    std::string source_path_utf8;
    levels::LaunchOptions options;
    sim::LevelSim simulation;
    LevelControls controls;
    std::chrono::steady_clock::time_point readiness_deadline{std::chrono::steady_clock::now() +
                                                             std::chrono::minutes{2}};
};

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
struct Application::PlayState {
    memory::BumpResource arena{memory::BumpResource::default_capacity_bytes,
                               *sbx::memory::mimalloc_resource()};
    std::optional<ActiveLevel> level;
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

namespace {
auto capture_exceptions(ApplicationErrors& errors, auto operation) -> ApplicationResult {
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-exceptions"
#endif
    try {
        return operation();
    } catch (std::exception const& error) {
        return std::unexpected{errors.add(ApplicationError::UnexpectedException, error.what())};
    } catch (...) {
        return std::unexpected{errors.add(ApplicationError::UnexpectedException,
                                          "Unexpected exception while running the game")};
    }
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
}

auto lifecycle_result(host::UnrealMessageKind kind, ApplicationErrors& errors)
    -> ApplicationResult {
    using enum host::UnrealMessageKind;
    switch (kind) {
        case CriticalError:
            return std::unexpected{errors.add(ApplicationError::CriticalEngineFailure,
                                              "Unreal reported a critical error")};
        case MainMenuFailed:
            return std::unexpected{
                errors.add(ApplicationError::PresentMainMenu,
                           "Unreal could not initialize the main menu. See the game log.")};
        case PausePresentationFailed:
            return std::unexpected{
                errors.add(ApplicationError::PresentPause,
                           "Could not update the pause presentation. See the game log.")};
        default:
            return {};
    }
}

void include_lifecycle_failures(ApplicationErrors& errors,
                                ApplicationResult& result,
                                host::UnrealMessages const& incoming) {
    for (auto const message : incoming.order) {
        errors.include_failure(result, lifecycle_result(message.kind, errors));
    }
}
}
/* **************************************** */
// Process lifecycle
/* **************************************** */
Application::Application(ApplicationErrors& errors,
                         Window window,
                         PlayerSettings settings,
                         profiles::ProfileManager profiles,
                         std::filesystem::path scripts_directory,
                         std::unique_ptr<levels::authoring::CatalogReadResult> initial_catalog,
                         RunMode run_mode)
    : errors_{errors}
    , window_{std::move(window)}
    , settings_{std::move(settings)}
    , profiles_{std::move(profiles)}
    , input_{*window_.sdl_window(), settings_.applied().controls, endpoint_}
    , scripts_directory_{std::move(scripts_directory)}
    , initial_catalog_{std::move(initial_catalog)}
    , run_mode_{run_mode} {
    menu_.settings_draft().begin(settings_.applied(), settings_.defaults());
}

auto Application::run(std::wstring const& engine_command_line,
                      std::filesystem::path const& level_path,
                      StartupTimings& timings) -> ApplicationResult {
    endpoint_.clear();
    auto const capabilities{query_system_capabilities()};
    timings.mark("Query system capabilities");
    endpoint_.present_capabilities(capabilities);
    endpoint_.present_keyboard(input_.keyboard());
    endpoint_.present_menu(menu_.presentation());
    publish_settings();
    host::UnrealMessages incoming{};
    timings.mark("Publish initial presentation state");
    if (auto result{start_engine(
            window_, engine_command_line, settings_.launch_display_mode(), endpoint_, incoming)};
        !result) {
        auto failure{err<ApplicationResult>(
            errors_.add(ApplicationError::StartEngine, std::move(result.error())))};
        include_lifecycle_failures(errors_, failure, incoming);
        return failure;
    }

    timings.mark("Start Unreal");
    auto result{capture_exceptions(errors_, [&] { return play(level_path, incoming, timings); })};
    incoming = {};
    auto shutdown{capture_exceptions(errors_, [&]() -> ApplicationResult {
        if (auto status{shutdown_engine(window_, endpoint_, incoming)}; !status) {
            return std::unexpected{
                errors_.add(ApplicationError::ShutdownEngine, std::move(status.error()))};
        }
        return {};
    })};
    errors_.include_failure(result, shutdown);
    include_lifecycle_failures(errors_, result, incoming);
    return result;
}

/* **************************************** */
// Endpoint replies
/* **************************************** */
auto Application::consume_replies(host::UnrealMessages const& incoming, LevelControls* level)
    -> ApplicationResult {
    auto const& menu{menu_.presentation()};
    for (auto const handle : incoming.order) {
        auto const index{handle.index};
        using enum host::UnrealMessageKind;
        switch (handle.kind) {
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
                    work_.recover_to_main_menu(
                        errors_.add(ApplicationError::ReleaseLevelWorld,
                                    "Level world was released unexpectedly"));
                }
                break;
            case ExitRequested:
                work_.order.push_back(ApplicationWork::make_quit());
                break;
            case Hit:
                if (auto update{menu_.activate(incoming.hits[index].copy(),
                                               settings_.view(),
                                               window_.supported_resolutions())}) {
                    apply_menu(std::move(*update), level);
                }
                break;
            case Action:
                if (level && phase_ == PresentationPhase::Presenting) {
                    handle_action(incoming.actions[index], *level);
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
                            request_navigation(MenuDestination::make_pause_item(event.item), level);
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
                if (!menu.navigation_blocked() &&
                    incoming.with_setting_value(handle, [&](auto value) {
                        return settings_.view().set_setting(menu_.settings_draft(),
                                                            handle.setting,
                                                            value,
                                                            window_.supported_resolutions());
                    })) {
                    menu_.select(handle.setting);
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
                if (auto result{finish_viewport(incoming.viewport_results[index])}; !result) {
                    return result;
                }
                break;
            case Applied: {
                auto const& reply{incoming.settings_results[index]};
                if (reply.operation == host::PreferenceOperation::Startup) {
                    if (!reply.error.empty()) {
                        return std::unexpected{
                            errors_.add(ApplicationError::ApplySettings, std::string{reply.error})};
                    }
                } else {
                    finish_preferences(reply);
                }
                break;
            }
            case LevelInitialized: {
                if (!level || (phase_ != PresentationPhase::Initializing &&
                               phase_ != PresentationPhase::AwaitingWorld)) {
                    break;
                }
                auto const& error{incoming.level_results[index]};
                if (!error.empty()) {
                    phase_ = PresentationPhase::Released;
                    work_.recover_to_main_menu(
                        errors_.add(ApplicationError::InitializeLevel, std::string{error}));
                    break;
                }
                phase_ = PresentationPhase::Presenting;
                auto const mode{level->launch_mode};
                if (mode == levels::LaunchMode::Running) {
                    level->set_simulation_mode(mode);
                } else if (level->context == levels::ControlContext::Player ||
                           level->context == levels::ControlContext::Observer) {
                    handle_action(host::PlayerAction::OpenPause, *level);
                }
                level->previous_frame = std::chrono::steady_clock::now();
                break;
            }
            case MainMenuFailed:
            case CriticalError:
            case PausePresentationFailed:
                return lifecycle_result(handle.kind, errors_);
        }
    }
    return {};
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
void Application::handle_action(host::PlayerAction action, LevelControls& level) {
    auto const& menu{menu_.presentation()};
    using enum host::PlayerAction;
    switch (action) {
        case OpenPause:
            if (menu.screen != MenuScreen::Closed ||
                level.simulation.state() == sim::LevelState::Stopped) {
                return;
            }
            menu_.open(MenuScreen::Pause);
            level.set_simulation_mode(levels::LaunchMode::Paused);
            endpoint_.present_menu(menu);
            endpoint_.send(host::NativeMessageKind::OpenPause);
            break;
        case RequestResume:
            if (menu.screen == MenuScreen::Pause && !menu.navigation_blocked()) {
                request_navigation(MenuDestination::make_pause_item(host::PauseMenuItem::Resume),
                                   &level);
                return;
            }
            break;
        case BenchmarkNext:
            level.benchmark_action = level.benchmark_action == host::BenchmarkAction::End
                                       ? host::BenchmarkAction::ToggleSimulation
                                       : host::BenchmarkAction::End;
            endpoint_.select_benchmark(level.benchmark_action);
            break;
        case BenchmarkActivate:
            handle_action(level.benchmark_action == host::BenchmarkAction::End ? EndBenchmark
                                                                               : ToggleBenchmark,
                          level);
            return;
        case ToggleBenchmark:
            level.set_simulation_mode(level.simulation.requested_state() == sim::LevelState::Running
                                          ? levels::LaunchMode::Paused
                                          : levels::LaunchMode::Running);
            break;
        case EndBenchmark:
            work_.order.push_back(ApplicationWork::make_return_to_main_menu());
            return;
    }
}
void Application::request_navigation(MenuDestination destination, LevelControls* level) {
    if (menu_.confirm_navigation(destination)) {
        present_menu({menu_.presentation().focus, MenuOperation::Focus});
        return;
    }

    navigate_to(destination, level);
}
void Application::navigate_to(MenuDestination destination, LevelControls* level) {
    auto const screen{menu_.presentation().screen};
    switch (destination.kind()) {
        case MenuDestinationKind::Page: {
            if (screen != MenuScreen::Main) {
                return;
            }
            auto const page{destination.page()};
            if (page == MainMenuItem::Quit) {
                work_.order.push_back(ApplicationWork::make_quit());
                return;
            }

            if (page == MainMenuItem::Video) {
                if (auto result{window_.refresh_resolutions()}; !result) {
                    show_error(ApplicationError::SynchronizeViewport, std::move(result.error()));
                    return;
                }
                publish_settings();
            }

            menu_.select_page(page);
            present_menu({page, MenuOperation::Activate});
            return;
        }
        case MenuDestinationKind::PauseItem:
            if (screen != MenuScreen::Pause) {
                return;
            }
            break;
        case MenuDestinationKind::None:
            std::unreachable();
    }

    using enum host::PauseMenuItem;
    auto const item{destination.pause_item()};
    switch (item) {
        case Resume:
            if (level && phase_ == PresentationPhase::Presenting) {
                level->set_simulation_mode(levels::LaunchMode::Running);
                menu_.open(MenuScreen::Closed);
                endpoint_.present_menu(menu_.presentation());
                endpoint_.close_pause(level->context);
            }
            return;
        case Controls:
        case Audio:
            menu_.select_page(item == Audio ? MainMenuItem::Audio : MainMenuItem::Controls);
            present_menu(menu_.select(menu_.primary_target(settings_.view())));
            break;
        case LevelSelect:
            work_.order.push_back(ApplicationWork::make_return_to_main_menu());
            return;
        case Quit:
            work_.order.push_back(ApplicationWork::make_quit());
            return;
    }
}
void Application::dispatch_menu_command(InputCommand command, LevelControls* level) {
    auto& draft{menu_.settings_draft()};
    switch (command.kind()) {
        case InputCommandKind::Action:
            return;
        case InputCommandKind::Capture:
            draft.capture_binding(command.capture());
            present_menu({draft.binding_edit().mapping, MenuOperation::BindingPrompt});
            return;
        case InputCommandKind::Navigation:
            break;
    }

    auto const navigation{command.navigation()};
    if (draft.binding_edit().prompt != BindingPrompt::Closed) {
        draft.navigate_binding(navigation);
        present_menu({draft.binding_edit().mapping, MenuOperation::BindingPrompt});
        return;
    }

    auto const& menu{menu_.presentation()};
    if (menu.screen == MenuScreen::Pause &&
        (menu.focus.kind == MenuTarget::Kind::PauseItem || navigation == MenuCommand::Back) &&
        !menu.navigation_blocked()) {
        auto const before{menu.focus};
        if (auto item{menu_.navigate_pause(navigation)}) {
            request_navigation(MenuDestination::make_pause_item(*item), level);
            return;
        }
        if (before != menu.focus) {
            present_menu({menu.focus, MenuOperation::Focus});
        }
    } else if (auto update{
                   menu_.navigate(navigation, settings_.view(), window_.supported_resolutions())}) {
        apply_menu(std::move(*update), level);
        return;
    }
}
void Application::dispatch_level_command(InputCommand command, LevelControls& level) {
    auto const action{command.kind() == InputCommandKind::Action};
    if (action && phase_ != PresentationPhase::Presenting) {
        return;
    }

    if (action) {
        handle_action(command.action(), level);
    } else {
        dispatch_menu_command(command, &level);
    }
}
auto Application::process_input(std::chrono::steady_clock::time_point& previous_input,
                                LevelControls* level) -> ApplicationResult {
    auto const current_route = [&] { return level ? level_route(*level) : menu_route(); };
    auto const now{std::chrono::steady_clock::now()};
    auto const seconds{std::min(
        0.1, std::chrono::duration<double>{now - std::exchange(previous_input, now)}.count())};
    if (menu_.presentation().transaction == SettingsTransaction::ConfirmDisplay &&
        now >= menu_.presentation().display_deadline) {
        revert_display(host::ViewportOperation::Revert);
    }

    auto const window{input_.poll()};
    window_.queue_activations(endpoint_);
    if (window.close_requested()) {
        work_.order.push_back(ApplicationWork::make_quit());
        return {};
    }
    if (window.keyboard_changed()) {
        endpoint_.present_keyboard(input_.keyboard());
    }
    if (window.display_changed() && menu_.presentation().screen == MenuScreen::Main &&
        menu_.presentation().page == MainMenuItem::Video) {
        if (auto result{window_.refresh_resolutions()}; !result) {
            return std::unexpected{
                errors_.add(ApplicationError::SynchronizeViewport, std::move(result.error()))};
        }
        publish_settings();
    }
    if (window.viewport_changed()) {
        if (auto result{window_.synchronize_resize(settings_, endpoint_)}; !result) {
            return std::unexpected{
                errors_.add(ApplicationError::SynchronizeViewport, std::move(result.error()))};
        }
        publish_settings();
    }

    auto const consume_commands = [&] {
        for (std::size_t i{}; i < input_.commands().size(); ++i) {
            auto const command{input_.commands()[i]};
            if (level) {
                dispatch_level_command(command, *level);
            } else {
                dispatch_menu_command(command, nullptr);
            }
        }
        input_.clear_commands();
    };

    for (;;) {
        input_.synchronize(current_route(), menu_.input_mode());
        if (!input_.commands().empty()) {
            consume_commands();
            continue;
        }
        if (!input_.has_pending_events()) {
            break;
        }
        auto const awaiting_slate{input_.map_pending_events()};
        consume_commands();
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
    return {};
}

void Application::apply_menu(MenuUpdate update, LevelControls* level) {
    auto const& menu{menu_.presentation()};
    if (update.operation != MenuOperation::Activate) {
        present_menu(std::move(update));
        return;
    }
    auto const& target{update.target};
    if (target.kind == MenuTarget::Kind::PauseItem) {
        request_navigation(MenuDestination::make_pause_item(target.pause_item()), level);
        return;
    }
    if (target.kind == MenuTarget::Kind::Page) {
        request_navigation(MenuDestination::make_page(target.page()), level);
        return;
    }
    if (target.kind == MenuTarget::Kind::Profile || target.kind == MenuTarget::Kind::Outcome) {
        publish_profiles();
    }
    if (target.kind != MenuTarget::Kind::Control) {
        present_menu(std::move(update));
        return;
    }
    using enum MenuControl;
    switch (target.control()) {
        case ReturnToLevels:
            work_.order.push_back(ApplicationWork::make_return_to_main_menu());
            return;
        case Launch: {
            auto const entry{
                std::ranges::find_if(available_levels_, [&menu](auto const& candidate) {
                    return candidate.definition.metadata().id.value == menu.selected_level;
                })};
            auto const options{menu.launch_options()};
            if (!options) {
                return;
            }
            if (entry == available_levels_.end()) {
                work_.recover_to_main_menu(errors_.add(
                    ApplicationError::LoadLevel, "The selected level is no longer available."));
                return;
            }
            work_.launch({std::move(*entry), *options});
            available_levels_.clear();
            return;
        }
        case Save:
        case Apply:
        case KeepDisplay:
            apply_preferences();
            return;
        case RevertDisplay:
            revert_display(host::ViewportOperation::Revert);
            return;
        case Stay:
        case Discard:
            work_.close_settings_prompt(menu_,
                                        target.control() == Discard ? SettingsPromptResult::Discard
                                                                    : SettingsPromptResult::Stay);
            return;
        case ConfirmCreate:
        case ActivateProfile:
        case RefreshProfiles:
        case ResetProfile:
            profile_action(target.control());
            return;
        default:
            present_menu(std::move(update));
            break;
    }
}

/* **************************************** */
// Preferences and display confirmation
/* **************************************** */
void Application::apply_preferences() {
    auto& draft{menu_.settings_draft()};
    auto const& menu{menu_.presentation()};
    auto const category{settings_category(menu.page)};
    if (!category || menu.transaction == SettingsTransaction::Saving || !draft.is_dirty()) {
        return;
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
            show_error(ApplicationError::ConfigureWindow, std::move(result.error()));
            menu_.set_transaction(SettingsTransaction::Editing);
            if (window_.has_preview()) {
                revert_display(host::ViewportOperation::Rollback);
            }
        } else {
            menu_.set_transaction(SettingsTransaction::Saving);
        }
        present_menu({menu.focus, MenuOperation::Focus});
        return;
    }
    menu_.set_transaction(SettingsTransaction::Saving);
    endpoint_.present_menu(menu);
    if (*category == GameSettingCategory::Video || *category == GameSettingCategory::Audio) {
        endpoint_.apply_settings({host::PreferenceOperation::Save, *category, values});
        return;
    }
    finish_preferences({host::PreferenceOperation::Save, *category, {}});
}
void Application::revert_display(host::ViewportOperation operation) {
    auto result{window_.revert_preview(endpoint_, operation)};
    if (result) {
        menu_.set_transaction(SettingsTransaction::Saving);
    } else {
        show_error(ApplicationError::ConfigureWindow, std::move(result.error()));
        menu_.set_transaction(SettingsTransaction::ConfirmDisplay);
        menu_.restart_display_deadline();
    }
    present_menu({menu_.presentation().focus, MenuOperation::RefreshSettings});
}
auto Application::finish_viewport(host::ViewportResult result) -> ApplicationResult {
    using enum host::ViewportOperation;
    constexpr auto mismatch{"Slate or Unreal viewport differs from the host client area"};
    switch (result.operation) {
        case Show:
        case Resize:
            if (!result.synchronized) {
                return std::unexpected{
                    errors_.add(ApplicationError::SynchronizeViewport, mismatch)};
            }
            break;
        case Preview:
            if (!result.synchronized) {
                show_error(ApplicationError::SynchronizeViewport, mismatch);
                menu_.set_transaction(SettingsTransaction::Editing);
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
            } else {
                show_error(ApplicationError::SynchronizeViewport, mismatch);
                menu_.set_transaction(SettingsTransaction::ConfirmDisplay);
                menu_.restart_display_deadline();
            }
            present_menu({menu_.presentation().focus, MenuOperation::RefreshSettings});
            break;
    }
    return {};
}
void Application::finish_preferences(host::SettingsAppliedView reply) {
    auto& draft{menu_.settings_draft()};
    if (reply.operation == host::PreferenceOperation::Restore) {
        if (!reply.error.empty()) {
            show_error(ApplicationError::ApplySettings, std::string{reply.error});
        }
        return;
    }
    auto const category{reply.category};
    auto const& values{draft.pending()};
    auto const& original{draft.applied()};
    ApplicationResult result;
    if (!reply.error.empty()) {
        result =
            std::unexpected{errors_.add(ApplicationError::ApplySettings, std::string{reply.error})};
    }
    if (result && category == GameSettingCategory::Video) {
        if (auto verified{window_.verify_preview()}; !verified) {
            result = std::unexpected{
                errors_.add(ApplicationError::ConfigureWindow, std::move(verified.error()))};
        }
    }
    if (result) {
        if (auto saved{settings_.save_category(category, values, original)}; !saved) {
            result = std::unexpected{
                errors_.add(ApplicationError::SaveSettings, std::move(saved.error()))};
        }
    }
    if (!result) {
        menu_.set_transaction(SettingsTransaction::Editing);
        if (category == GameSettingCategory::Video && window_.has_preview()) {
            revert_display(host::ViewportOperation::Rollback);
        }
        if (category == GameSettingCategory::Video || category == GameSettingCategory::Audio) {
            endpoint_.apply_settings({host::PreferenceOperation::Restore, category, original});
        }
        endpoint_.show_error(errors_.message(result.error()));
        present_menu({menu_.presentation().focus, MenuOperation::RefreshSettings});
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
        work_.close_settings_prompt(menu_, SettingsPromptResult::Saved);
    }
}
void Application::show_error(ApplicationError reason, std::string message) {
    auto const error{errors_.add(reason, std::move(message))};
    endpoint_.show_error(errors_.message(error));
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
    std::string detail;
    switch (action) {
        case MenuControl::ConfirmCreate: {
            auto created{profiles_.create_profile(menu_.profile_display_name())};
            result = created.result;
            detail = std::move(created.error);
            if (result == Result::succeeded) {
                menu_.select_profile_page(ProfilePage::Browse);
            }
            endpoint_.profile_result(result);
            break;
        }
        case MenuControl::ActivateProfile:
            if (auto saved{profiles_.activate_profile(menu_.presentation().selected_profile_id)};
                !saved) {
                detail = std::move(saved.error());
                result = Result::persistence_failed;
            }
            break;
        case MenuControl::ResetProfile:
#if IOJ_SHIPPING
            return;
#else
            if (auto saved{profiles_.reset_test_profile(profiles::sample_profile_records())};
                !saved) {
                detail = std::move(saved.error());
                result = Result::persistence_failed;
            }
            break;
#endif
        case MenuControl::RefreshProfiles:
            if (auto loaded{profiles_.refresh()}; !loaded) {
                detail = std::move(loaded.error());
                result = Result::persistence_failed;
            }
            break;
        default:
            std::unreachable();
    }
    if (result == Result::succeeded) {
        profile_browser_.invalidate();
        if (action != MenuControl::RefreshProfiles) {
            menu_.select_profile(profiles_.active_profile_id());
        }
    } else if (result == Result::persistence_failed) {
        auto const error{errors_.add(ApplicationError::SaveProfile, std::move(detail))};
        std::println(stderr, "{}", errors_.message(error));
    }
    publish_profiles();
}
auto Application::open_main_menu(PlayState& state, std::string error) -> ApplicationResult {
    if (state.level) {
        menu_.remember_level(state.level->simulation.level_metadata().id.value);
        ApplicationResult result;
        close_level(state, {}, result);
        if (!result) {
            return result;
        }
    }

    menu_.open(MenuScreen::Main, !menu_.presentation().selected_level.empty());
    endpoint_.present_menu(menu_.presentation());
    phase_ = PresentationPhase::Returning;
    endpoint_.open_menu(std::move(error));
    return {};
}

/* **************************************** */
// Game loop
/* **************************************** */
auto Application::play(std::filesystem::path const& level_path,
                       host::UnrealMessages& incoming,
                       StartupTimings& timings) -> ApplicationResult {
    PlayState state;
    timings.mark("Allocate level play state");

    auto result{capture_exceptions(
        errors_, [&] { return run_turns(state, level_path, incoming, timings); })};
    close_level(state, {}, result);
    return result;
}
auto Application::start_presentation() -> ApplicationResult {
    if (phase_ != PresentationPhase::MainMenu) {
        return std::unexpected{
            errors_.add(ApplicationError::PresentMainMenu,
                        "Unreal did not initialize a playable world. See the game log.")};
    }

    for (auto category : {GameSettingCategory::Video, GameSettingCategory::Audio}) {
        endpoint_.apply_settings(
            {host::PreferenceOperation::Startup, category, settings_.view().applied_values});
    }
    if (settings_.launch_display_mode() != LaunchDisplayMode::Headless) {
        if (auto result{window_.show(settings_, endpoint_)}; !result) {
            return std::unexpected{
                errors_.add(ApplicationError::ConfigureWindow, std::move(result.error()))};
        }
        publish_settings();
    }
    return {};
}
auto Application::queue_direct_launch(std::filesystem::path const& level_path)
    -> ApplicationResult {
    auto definition{
        levels::authoring::DefinitionReader::for_level(level_path).read_level_file(level_path)};
    if (!definition) {
        return std::unexpected{errors_.add(ApplicationError::LoadLevel,
                                           levels::format_diagnostics(definition.error()))};
    }
    levels::LaunchOptions options;
    options.control_context =
        definition->camera() ? levels::ControlContext::Observer : levels::ControlContext::Player;
    work_.launch({{std::move(*definition), level_path}, options, true});
    return {};
}
auto Application::run_turns(PlayState& state,
                            std::filesystem::path const& level_path,
                            host::UnrealMessages& incoming,
                            StartupTimings& timings) -> ApplicationResult {
    auto previous_input{std::chrono::steady_clock::now()};
    bool startup{true};
    bool direct_launch_pending{!level_path.empty()};
    bool completed_frame{};

    for (;;) {
        auto* controls{state.level ? &state.level->controls : nullptr};
        if (auto result{consume_replies(incoming, controls)}; !result) {
            return result;
        }

        if (startup || direct_launch_pending) {
            auto const quitting{
                std::ranges::contains(work_.order, LoopControl::Quit, &ApplicationWork::kind)};
            if (!quitting) {
                if (startup) {
                    initial_catalog_.reset();
                    timings.mark("Consume initial engine replies");
                }
                auto result{startup ? start_presentation() : queue_direct_launch(level_path)};
                if (!result) {
                    return result;
                }
            }
            if (!startup) {
                direct_launch_pending = false;
            }
        }

        if (!startup) {
            if (auto result{process_input(previous_input, controls)}; !result) {
                return result;
            }
        }
        auto const only_completion{work_.order.size() == 1 &&
                                   work_.order.front().kind() == LoopControl::Completed};
        if (!startup && !completed_frame && (work_.order.empty() || only_completion) &&
            run_mode_ == RunMode::ExitWhenReady) {
            if ((state.level && phase_ == PresentationPhase::Presenting) ||
                (!state.level && phase_ == PresentationPhase::MainMenu)) {
                work_.order.push_back(ApplicationWork::make_ready());
            } else if (state.level &&
                       std::chrono::steady_clock::now() >= state.level->readiness_deadline) {
                return std::unexpected{
                    errors_.add(ApplicationError::AwaitReadiness,
                                "Timed out waiting for level readiness. See the game log.")};
            }
        }

        auto const should_exit{dispatch_work(state, completed_frame && only_completion)};
        work_.finish_batch();
        if (!should_exit) {
            return std::unexpected{should_exit.error()};
        }
        if (*should_exit) {
            return {};
        }

        if (startup) {
            timings.mark("Prepare initial menu presentation");
        }
        completed_frame = false;
        window_.queue_activations(endpoint_);
        if (state.level) {
            prepare_level_frame(*state.level);
            completed_frame = phase_ == PresentationPhase::Presenting && work_.has_level_result();
        }

        if (auto engine{tick_engine(endpoint_, incoming)}; !engine) {
            auto failure{err<ApplicationResult>(
                errors_.add(ApplicationError::TickEngine, std::move(engine.error())))};
            include_lifecycle_failures(errors_, failure, incoming);
            return failure;
        }

        if (startup) {
            timings.mark("First Unreal tick");
            timings.report();
            startup = false;
        }
    }
}
auto Application::dispatch_work(PlayState& state, bool dispatch_completion)
    -> std::expected<bool, ErrorHandle> {
    // A handler can append work to this batch.
    for (std::size_t i{}; i < work_.order.size(); ++i) {
        auto const item{work_.order[i]};
        ApplicationResult result;
        switch (item.kind()) {
            case LoopControl::CloseSettingsPrompt: {
                if (menu_.presentation().transaction != SettingsTransaction::Closing) {
                    break;
                }
                present_menu(menu_.close_settings_prompt(item.close_settings_prompt()));
                break;
            }
            case LoopControl::Navigate:
                navigate_to(item.navigate(), state.level ? &state.level->controls : nullptr);
                break;
            case LoopControl::Launch: {
                auto request{std::move(work_.launches[item.launch().value()])};
                close_level(state, {}, result);
                if (result) {
                    available_levels_.clear();
                    result = start_level(state, std::move(request));
                }
                break;
            }
            case LoopControl::ReturnToMainMenu:
                if (run_mode_ == RunMode::ExitWhenReady) {
                    return std::unexpected{errors_.add(ApplicationError::AwaitReadiness,
                                                       "Level startup was cancelled")};
                }
                result = open_main_menu(state);
                break;
            case LoopControl::RecoverToMainMenu: {
                auto const error{item.recover_to_main_menu()};
                if (run_mode_ == RunMode::ExitWhenReady) {
                    return std::unexpected{error};
                }
                result = open_main_menu(state, errors_.message(error));
                break;
            }
            case LoopControl::Completed:
                if (dispatch_completion) {
                    assert(state.level);
                    close_level(state, work_.take_level_result(item.completed()), result);
                }
                break;
            case LoopControl::Ready:
                if (state.level) {
                    std::println("Ready: {}", state.level->source_path_utf8);
                } else {
                    std::println("Ready: MainMenu");
                }
                return true;
            case LoopControl::Quit:
                if (run_mode_ == RunMode::ExitWhenReady) {
                    return std::unexpected{errors_.add(ApplicationError::AwaitReadiness,
                                                       "Engine exited before readiness")};
                }
                return true;
        }

        if (!result) {
            return std::unexpected{result.error()};
        }
    }
    return false;
}

/* **************************************** */
// Catalog and profiles
/* **************************************** */
void Application::publish_catalog() {
    auto const& scripts_directory{scripts_directory_};
    available_levels_.clear();
    auto initial{std::move(initial_catalog_)};
    auto const catalog_path{scripts_directory / "catalog.scm"};
    auto loaded{initial ? std::move(*initial)
                        : levels::authoring::DefinitionReader{}.read_root_file(catalog_path)};
    auto const directory{path_to_utf8(scripts_directory)};
    if (!loaded) {
        menu_.clear_catalog();
        auto const error{
            errors_.add(ApplicationError::LoadCatalog, levels::format_diagnostics(loaded.error()))};
        endpoint_.present_catalog({directory, errors_.message(error), {}, {}});
        return;
    }

    auto rows{bridge::make_catalog_rows(
        *loaded, profiles_.active_records(), settings_.application().unlock_all_levels())};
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
    auto const profile_ids{profiles_.profile_ids()};
    auto const& active_profile_id{profiles_.active_profile_id()};
    menu_.replace_profiles(std::vector(std::from_range, profile_ids), active_profile_id);
    presentation::ProfilePresentation view{
        .active_profile_id = active_profile_id,
        .profile_ids = std::vector(std::from_range, profile_ids),
        .report = {},
        .error = {},
    };
    if (!menu.selected_profile_id.empty()) {
        if (auto report{profile_browser_.load_profile_report(profiles_, menu.selected_profile_id)};
            !report) {
            std::println(stderr, "{}", report.error());
            view.error = std::move(report.error());
        }
    }
    if (auto const* report{profile_browser_.loaded_profile_report()}) {
        view.report = *report;
    }
    std::vector<std::string> outcome_ids;
    if (view.report && view.report->metadata.profile_id.ref() == menu.selected_profile_id) {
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
auto Application::start_level(PlayState& state, LaunchRequest request) -> ApplicationResult {
    auto const launch_failure =
        [this, direct = request.direct](std::string message) -> ApplicationResult {
        auto const error{errors_.add(ApplicationError::InitializeLevel, std::move(message))};
        if (direct) {
            return std::unexpected{error};
        }
        work_.recover_to_main_menu(error);
        return {};
    };
    auto& options{request.options};
    if (settings_.application().start_levels_paused()) {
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

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-exceptions"
#endif
    try {
        std::optional<sim::LevelResult> tick_zero_end_result;
        state.level.emplace(
            state.arena, std::move(request), std::move(*built), tick_zero_end_result);
        if (tick_zero_end_result) {
            work_.complete_level(*tick_zero_end_result);
        }
    } catch (std::exception const& error) {
        return launch_failure(error.what());
    }
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

    menu_.open(MenuScreen::Closed);
    endpoint_.present_menu(menu_.presentation());
    phase_ = PresentationPhase::AwaitingWorld;
    endpoint_.send(host::NativeMessageKind::OpenLevel);
    return {};
}
void Application::close_level(PlayState& state,
                              std::optional<sim::LevelResult> completed,
                              ApplicationResult& result) {
    if (!state.level) {
        return;
    }
    if (!result) {
        endpoint_.clear();
    }
    auto finalized{capture_exceptions(errors_, [&]() -> ApplicationResult {
        auto& simulation{state.level->simulation};
        auto const show_results{completed.has_value()};
        if (!completed) {
            completed = work_.take_pending_level_result();
        }
        if (!completed) {
            completed = simulation.stop_run(sim::RunEndReason::WorldEnd);
        }
        assert(completed);
        finish_level(simulation, *completed, show_results, result);
        return {};
    })};
    if (!finalized) {
        endpoint_.clear();
        errors_.include_failure(result, finalized);
    }
    state.level.reset();
}
void Application::prepare_level_frame(ActiveLevel& level) {
    auto& simulation{level.simulation};
    if (phase_ == PresentationPhase::Initializing) {
        auto const setup{bridge::make_level_presentation_setup(
            level.source.definition, level.source_path_utf8, level.options)};
        endpoint_.initialize_level(
            {bridge::level_init(setup, simulation), bridge::level_frame(simulation)});
    } else if (phase_ == PresentationPhase::Presenting) {
        simulation.append_player_input(input_.ship_input());
        auto const now{std::chrono::steady_clock::now()};
        auto const seconds{std::min(
            0.1,
            std::chrono::duration<double>{now - std::exchange(level.controls.previous_frame, now)}
                .count())};
        if (auto result{simulation.advance(seconds)}) {
            work_.complete_level(*result);
        }
        auto const frame{bridge::level_frame(simulation)};
        auto const visual_seconds{
            simulation.state() == sim::LevelState::Running || !frame.events.ticks.empty() ? seconds
                                                                                          : 0.0};
        endpoint_.present_frame({visual_seconds, frame});
    }
}
void Application::finish_level(sim::LevelSim& simulation,
                               sim::LevelResult const& result,
                               bool show_results,
                               ApplicationResult& play_result) {
    auto const completed{bridge::completed_level(simulation, result)};
    auto const score{profiles::make_level_score(completed, profiles::current_timestamp())};
    bool new_best_time{};
    if (score) {
        auto saved{profiles_.append_score_record(*score)};
        if (saved) {
            new_best_time = *saved;
            profile_browser_.invalidate();
            publish_profiles();
        } else {
            auto const error{errors_.add(ApplicationError::SaveScore, std::move(saved.error()))};
            if (play_result) {
                std::println(stderr, "{}", errors_.message(error));
            } else {
                errors_.include_failure(play_result, std::unexpected{error});
            }
        }
    }

    if (phase_ == PresentationPhase::Presenting) {
        phase_ = PresentationPhase::Released;
        if (show_results) {
            menu_.open(MenuScreen::Completion);
        }
        endpoint_.present_menu(menu_.presentation());
        endpoint_.finish_level({completed, new_best_time, show_results});
    }
}
}
