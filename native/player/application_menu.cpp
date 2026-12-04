#include "player/application.h"
#include "player/application_errors.h"
#include "player/application_work.h"
#include "player/input/input_system.h"
#include "player/level_controls.h"
#include "player/native_endpoint.h"
#include "player/window.h"
#include <ioj/bridge/level_catalog.h>
#include <ioj/files.h>
#include <ioj/host/messages.h>
#include <ioj/input/input_command.h>
#include <ioj/levels/authoring/definition_reader.h>
#include <ioj/levels/launch_options.h>
#include <ioj/menu/menu_destination.h>
#include <ioj/menu/player_menu.h>
#include <ioj/presentation/level_catalog.h>
#include <ioj/settings/game_settings_edit_state.h>
#include <ioj/settings/player_settings.h>
#include <ioj/sim/levels/level_sim.h>

#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstddef>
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
            endpoint_.open_pause();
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
#if !IOJ_SHIPPING
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-union"
#endif
auto SDLCALL Application::filter_diagnostics_event(void* application, SDL_Event* event) -> bool {
    auto& app{*static_cast<Application*>(application)};
    return !app.diagnostics_.process_event(*event);
}
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
#endif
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

#if !IOJ_SHIPPING
    PhysicalInputSystem::EventRoute const route{
        filter_diagnostics_event, this, [](void* application) {
            static_cast<Application*>(application)->show_diagnostics(true);
        }};
    auto const window{input_.poll(diagnostics_available_ ? &route : nullptr)};
#else
    auto const window{input_.poll()};
#endif
    window_.queue_activations(endpoint_);
    window_.update_placement(window.viewport_changed());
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
// Level catalog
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
        auto const& row{rows.levels[i]};
        if (row.unlocked) {
            available_levels_.emplace_back(std::move(*loaded->levels[i].definition), row.path);
        }
    }
    rows.directory = directory;
    endpoint_.present_catalog(std::move(rows));
}
}
