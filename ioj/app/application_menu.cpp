#include "app/active_level.h"
#include "app/application.h"
#include "app/application_errors.h"
#include "app/application_work.h"
#include "app/input/input_system.h"
#include "app/native_endpoint.h"
#include "app/window.h"
#include <ioj/bridge/level_catalog.h>
#include <ioj/files.h>
#include <ioj/host/messages.h>
#include <ioj/input/input_command.h>
#include <ioj/levels/authoring/definition_reader.h>
#include <ioj/levels/launch_options.h>
#include <ioj/menu/menu_destination.h>
#include <ioj/menu/player_menu.h>
#include <ioj/paths.h>
#include <ioj/presentation/level_catalog.h>
#include <ioj/settings/game_settings_edit_state.h>
#include <ioj/settings/launch_display_mode.h>
#include <ioj/settings/player_settings.h>
#include <ioj/sim/levels/level_sim.h>

#include <sandbox/profiling/scope.h>

#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <ranges>
#include <string>
#include <utility>
#include <vector>

namespace ioj {
/* **************************************** */
// Input and menu navigation
/* **************************************** */
auto Application::menu_route() const -> InputRoute {
    auto const& menu{menu_.presentation()};
    return {InputContext::Menu, menu.screen == MenuScreen::Pause && !menu.navigation_blocked()};
}
auto Application::level_route(ActiveLevel const& level) const -> InputRoute {
    if (menu_.presentation().screen != MenuScreen::Closed ||
        phase_ != PresentationPhase::Presenting) {
        return menu_route();
    }

    switch (level.control_context()) {
        case levels::ControlContext::Observer:
            return {InputContext::Observer};
        case levels::ControlContext::Benchmark:
            return {InputContext::Benchmark};
        case levels::ControlContext::Player: {
            auto const* ship{level.simulation.player_ship_simulation()};
            if (ship && ship->is_alive(level.simulation.entity_tables())) {
                return {InputContext::Gameplay};
            }
            break;
        }
        case levels::ControlContext::None:
            break;
    }
    return menu_route();
}
void Application::present_menu(MenuUpdate update) {
    endpoint_.present_menu(menu_.presentation(), std::move(update));
}
void Application::open_pause(ActiveLevel& level) {
    if (menu_.presentation().screen != MenuScreen::Closed ||
        level.simulation.state() == sim::LevelState::Stopped) {
        return;
    }

    menu_.open(MenuScreen::Pause);
    if (level.simulation.requested_state() == sim::LevelState::Running) {
        level.simulation.pause();
    }

    endpoint_.present_menu(menu_.presentation());
    endpoint_.open_pause();
}
void Application::handle_action(host::PlayerAction action, ActiveLevel& level) {
    auto const& menu{menu_.presentation()};
    using enum host::PlayerAction;
    switch (action) {
        case OpenPause:
            open_pause(level);
            break;
        case RequestResume:
            if (menu.screen == MenuScreen::Pause && !menu.navigation_blocked()) {
                request_navigation(MenuDestination::make_pause_item(host::PauseMenuItem::Resume));
            }
            break;
        case BenchmarkNext:
            endpoint_.select_benchmark(menu_.next_benchmark_action());
            break;
        case BenchmarkActivate:
            handle_action(menu_.selected_benchmark_action() == host::BenchmarkAction::End
                              ? EndBenchmark
                              : ToggleBenchmark,
                          level);
            break;
        case ToggleBenchmark:
            if (level.simulation.requested_state() == sim::LevelState::Running) {
                level.simulation.pause();
            } else {
                level.resume();
            }
            break;
        case EndBenchmark:
            work_.order.push_back(ApplicationWork::make_return_to_main_menu());
            break;
    }
}
void Application::request_navigation(MenuDestination destination) {
    if (menu_.confirm_navigation(destination)) {
        present_menu({menu_.presentation().focus, MenuOperation::Focus});
        return;
    }

    work_.order.push_back(ApplicationWork::make_navigate(destination));
}
void Application::open_menu_page(MainMenuItem page) {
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
}
void Application::resume_from_pause(ActiveLevel& level) {
    level.resume();
    menu_.open(MenuScreen::Closed);
    endpoint_.present_menu(menu_.presentation());
    endpoint_.close_pause(level.control_context());
}
void Application::dispatch_navigation(MenuDestination destination) {
    auto const screen{menu_.presentation().screen};
    switch (destination.kind()) {
        case MenuDestinationKind::None:
            return;
        case MenuDestinationKind::Page:
            if (screen == MenuScreen::Main) {
                open_menu_page(destination.page());
            }
            return;
        case MenuDestinationKind::PauseItem:
            if (screen != MenuScreen::Pause) {
                return;
            }
            break;
    }

    using enum host::PauseMenuItem;
    auto const item{destination.pause_item()};
    switch (item) {
        case Resume:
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
void Application::dispatch_menu_command(MenuCommand navigation) {
    auto& draft{menu_.settings_draft()};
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
            request_navigation(MenuDestination::make_pause_item(*item));
        } else if (before != menu.focus) {
            present_menu({menu.focus, MenuOperation::Focus});
        }
    } else if (auto update{
                   menu_.navigate(navigation, settings_.view(), window_.supported_resolutions())}) {
        apply_menu(std::move(*update));
    }
}
auto Application::process_input(std::chrono::steady_clock::time_point& previous_input,
                                InputRoute route,
                                auto on_action,
                                auto on_routed_input) -> ApplicationResult {
    auto const now{std::chrono::steady_clock::now()};
    auto const seconds{std::min(
        0.1, std::chrono::duration<double>{now - std::exchange(previous_input, now)}.count())};
    auto const window{input_.poll()};
    window_.queue_activations(endpoint_);
    if (window.close_requested()) {
        work_.order.assign(1, ApplicationWork::make_quit());
        return {};
    }

    if (menu_.presentation().transaction == SettingsTransaction::ConfirmDisplay &&
        now >= menu_.presentation().display_deadline) {
        revert_display(host::ViewportOperation::Revert);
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
    auto synchronize_resize = [&]() -> ApplicationResult {
        if (auto result{window_.synchronize_resize(settings_, endpoint_)}; !result) {
            return std::unexpected{
                errors_.add(ApplicationError::SynchronizeViewport, std::move(result.error()))};
        }
        if (!window_.has_preview()) {
            auto const& video{settings_.applied().video};
            menu_.settings_draft().set_running_display({video.window_mode, video.resolution});
        }
        publish_settings();
        auto const& menu{menu_.presentation()};
        if (!window_.has_preview() && menu.screen == MenuScreen::Main &&
            menu.page == MainMenuItem::Video) {
            present_menu({menu.focus, MenuOperation::RefreshSettings});
        }
        return {};
    };
    if (window.viewport_changed()) {
        if (auto result{synchronize_resize()}; !result) {
            return result;
        }
    }

    input_.synchronize(route, menu_.input_mode());
    input_.map_pending_events();
    if (!input_.has_pending_events()) {
        input_.repeat_navigation(seconds);
    }

    for (std::size_t i{}; i < input_.commands().size(); ++i) {
        auto const command{input_.commands()[i]};
        switch (command.kind()) {
            case InputCommandKind::ToggleFullscreen: {
                if (settings_.launch_display_mode() == LaunchDisplayMode::Headless ||
                    menu_.presentation().transaction != SettingsTransaction::Editing ||
                    window_.has_preview() || menu_.settings_draft().has_display_edits()) {
                    break;
                }
                if (auto result{window_.toggle_fullscreen()}; !result) {
                    show_error(ApplicationError::ConfigureWindow, std::move(result.error()));
                    break;
                }
                if (auto result{synchronize_resize()}; !result) {
                    return result;
                }
                break;
            }
            case InputCommandKind::Action:
                on_action(command.action());
                break;
            case InputCommandKind::Capture: {
                auto& draft{menu_.settings_draft()};
                draft.capture_binding(command.capture());
                present_menu({draft.binding_edit().mapping, MenuOperation::BindingPrompt});
                break;
            }
            case InputCommandKind::Navigation:
                dispatch_menu_command(command.navigation());
                break;
        }
    }

    on_routed_input(seconds);
    if (route.context == InputContext::Gameplay) {
        endpoint_.present_steering(input_.steering());
    }
    return {};
}

auto Application::process_input(std::chrono::steady_clock::time_point& previous_input)
    -> ApplicationResult {
    return process_input(previous_input, menu_route(), [](host::PlayerAction) {}, [](double) {});
}
auto Application::process_input(std::chrono::steady_clock::time_point& previous_input,
                                ActiveLevel& level) -> ApplicationResult {
    SANDBOX_PROFILE_SCOPE("Application::process_input");
    auto const route{level_route(level)};
    return process_input(
        previous_input,
        route,
        [&](host::PlayerAction action) {
            if (phase_ == PresentationPhase::Presenting) {
                handle_action(action, level);
            }
        },
        [&](double const seconds) {
            if (route.context == InputContext::Observer &&
                level_route(level).context == InputContext::Observer) {
                level.presentation.advance_camera(input_.observer_input(), seconds);
            }
        });
}

void Application::apply_menu(MenuUpdate update) {
    auto const& menu{menu_.presentation()};
    if (update.operation != MenuOperation::Activate) {
        present_menu(std::move(update));
        return;
    }
    auto const& target{update.target};
    if (target.kind == MenuTarget::Kind::PauseItem) {
        request_navigation(MenuDestination::make_pause_item(target.pause_item()));
        return;
    }
    if (target.kind == MenuTarget::Kind::Page) {
        request_navigation(MenuDestination::make_page(target.page()));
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
            break;
        case Launch: {
            auto const definitions{level_definitions()};
            auto const entry{std::ranges::find_if(definitions, [&menu](auto const& candidate) {
                return candidate.metadata().id.value == menu.selected_level;
            })};
            auto const options{menu.launch_options()};
            if (!options) {
                return;
            }
            if (entry == definitions.end()) {
                work_.recover_to_main_menu(errors_.add(
                    ApplicationError::LoadLevel, "The selected level is no longer available."));
                return;
            }
            auto const index{static_cast<std::uint16_t>(entry - definitions.begin())};
            work_.launch({LevelHandle{index, level_generation_}, *options});
            break;
        }
        case Save:
        case Apply:
        case KeepDisplay:
            apply_preferences();
            break;
        case RevertDisplay:
            revert_display(host::ViewportOperation::Revert);
            break;
        case Stay:
        case Discard:
            work_.close_settings_prompt(menu_,
                                        target.control() == Discard ? SettingsPromptResult::Discard
                                                                    : SettingsPromptResult::Stay);
            break;
        case ConfirmCreate:
        case ActivateProfile:
        case RefreshProfiles:
        case ResetProfile:
            profile_action(target.control());
            break;
        default:
            present_menu(std::move(update));
            break;
    }
}

/* **************************************** */
// Level catalog
/* **************************************** */
void Application::publish_catalog() {
    auto const& scripts_directory{scripts_directory_};
    clear_levels();
    auto initial{std::move(initial_catalog_)};
    auto const catalog_path{paths::catalog(scripts_directory)};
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
        *loaded, profiles_.active_records(), settings_.application().flags.unlock_all_levels())};
    auto const count{static_cast<std::size_t>(
        std::ranges::count(rows.levels, true, &presentation::LevelListing::unlocked))};
    if (count > LevelIndex::invalid) {
        menu_.clear_catalog();
        auto const error{errors_.add(ApplicationError::LoadCatalog,
                                     "Too many unlocked levels (maximum 65535).")};
        endpoint_.present_catalog({directory, errors_.message(error), {}, {}});
        return;
    }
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

    level_definitions_.reserve(count);
    level_source_paths_.reserve(count);
    auto const level_count{loaded->levels.size()};
    assert(rows.levels.size() == level_count);
    for (std::size_t i{}; i < level_count; ++i) {
        auto const& row{rows.levels[i]};
        if (row.unlocked) {
            append_level(std::move(*loaded->levels[i].definition), row.path);
        }
    }
    rows.directory = directory;
    endpoint_.present_catalog(std::move(rows));
}
}
