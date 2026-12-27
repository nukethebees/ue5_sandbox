#include "app/application.h"

#include "app/active_level.h"
#include "app/application_errors.h"
#include "app/application_work.h"
#include "app/cli_args.h"
#include "app/input/input_system.h"
#include "app/menu_ui.h"
#include "app/run_mode.h"
#include "app/window.h"
#include <ioj/bridge/level_catalog.h>
#include <ioj/bridge/level_score.h>
#include <ioj/constrained_numbers.h>
#include <ioj/files.h>
#include <ioj/input/input_actions.h>
#include <ioj/input/input_command.h>
#include <ioj/levels/authoring/definition_reader.h>
#include <ioj/levels/authoring/level_parser.h>
#include <ioj/levels/control_context.h>
#include <ioj/levels/launch_options.h>
#include <ioj/menu/main_menu.h>
#include <ioj/menu/menu_destination.h>
#include <ioj/paths.h>
#include <ioj/presentation/level_catalog.h>
#include <ioj/profiles/create_profile_result.h>
#include <ioj/profiles/profile_manager.h>
#include <ioj/profiles/sample_profile_records.h>
#include <ioj/profiles/save_browser.h>
#include <ioj/s7/sources.h>
#include <ioj/settings/game_settings_edit_state.h>
#include <ioj/settings/player_settings.h>
#include <ioj/sim/levels/level_result.h>
#include <ioj/sim/levels/level_sim.h>
#include <ioj/sim/levels/level_sim_init_data.h>
#include <ioj/sim/levels/level_simulation_builder.h>
#include <ioj/sim/levels/level_state.h>
#include <ioj/sim/levels/run_outcome.h>

#include <sandbox/profiling/scope.h>

#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <expected>
#include <filesystem>
#include <format>
#include <memory_resource>
#include <optional>
#include <print>
#include <ranges>
#include <string>
#include <utility>
#include <vector>

namespace ioj {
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
}

/* **************************************** */
// Process lifecycle
/* **************************************** */
Application::Application(ApplicationErrors& errors,
                         std::pmr::memory_resource& memory,
                         Window window,
                         s7::S7Sources sources,
                         PlayerSettings settings,
                         profiles::ProfileManager profiles,
                         std::filesystem::path scripts_directory)
    : errors_{errors}
    , memory_{memory}
    , work_{memory}
    , window_{std::move(window)}
    , sources_{std::move(sources)}
    , settings_{std::move(settings)}
    , profiles_{std::move(profiles)}
    , input_{*window_, settings_.applied().controls, settings_.application().observer, memory}
    , scripts_directory_{std::move(scripts_directory)}
    , level_definitions_{&memory} {
    menu_.settings_draft().begin(settings_.applied(), settings_.defaults());
}

auto Application::run(CliArgs const& args) -> ApplicationResult {
    audio_.initialize();
    if (args.command == CliCommand::MainMenu) {
        menu_.open(MenuScreen::Main);
    } else if (auto result{queue_direct_launch(args)}; !result) {
        return result;
    }

    auto previous_input{Clock::now()};
    std::size_t next_work{};
    while (next_work < work_.order.size() || menu_.screen() == MenuScreen::Main) {
        if (next_work == work_.order.size()) {
            work_.finish_batch();
            next_work = 0;
            process_input(previous_input, nullptr);
            if (work_.order.empty()) {
                draw_menu();
            }
            continue;
        }

        auto const item{work_.order[next_work++]};
        switch (item.kind()) {
            case LoopControl::Launch: {
                auto const request{work_.launches[item.launch().value()]};
                if (auto result{run_level_session(request, args.run_mode, next_work)}; !result) {
                    if (request.direct ||
                        errors_.reason(result.error()) == ApplicationError::UnexpectedException) {
                        return result;
                    }

                    std::println(stderr, "{}", errors_.message(result.error()));
                    menu_.open(MenuScreen::Main);
                }

                previous_input = Clock::now();
                break;
            }
            case LoopControl::ReturnToMainMenu:
                menu_.open(MenuScreen::Main);
                break;
            case LoopControl::Quit:
                return {};
            case LoopControl::CloseSettingsPrompt:
            case LoopControl::Navigate:
                dispatch_menu_work(item, nullptr);
                break;
        }
    }
    return {};
}

void Application::draw_menu() {
    auto const frame{menu_ui_.draw(menu_.screen(), window_size, input_.events(), 1.f, work_)};
    if (frame.event == MenuUiEvent::ButtonPressed) {
        audio_.play_button_pressed(settings_.applied().audio);
    }
}

/* **************************************** */
// Level lifecycle
/* **************************************** */
auto Application::queue_direct_launch(CliArgs const& args) -> ApplicationResult {
    auto definition{levels::authoring::DefinitionReader::for_level(args.level)
                        .read_script_file(sources_, args.level, "level-definition")
                        .and_then([&](s7::Ast const& ast) {
                            return levels::with_source_path(
                                levels::authoring::parse_level(ast, ast.root), args.level);
                        })};
    if (!definition) {
        return std::unexpected{errors_.add(ApplicationError::LoadLevel,
                                           levels::format_diagnostics(definition.error()))};
    }

    levels::LaunchOptions options;
    if (args.command == CliCommand::Observe) {
        options.observer_camera = args.camera;
    }
    if (options.observer_camera || definition->camera()) {
        options.control_context = levels::ControlContext::Observer;
    }

    work_.launch({append_level(std::move(*definition)), options, true});
    return {};
}

auto Application::run_level_session(LaunchRequest request, RunMode mode, std::size_t& next_work)
    -> ApplicationResult {
    auto index{resolve_level(request.level_handle)};
    if (!index) {
        return std::unexpected{errors_.add(ApplicationError::LoadLevel, std::move(index.error()))};
    }

    auto const& definition{level_definitions_[index->value()]};
    sim::LevelRunTiming const timing{
        .time_scale = PositiveFinite<double>::make(request.options.requested_time_scale.get()),
        .duration = request.options.simulated_duration,
    };
    auto built{sim::make_level_simulation_init_data(
        definition, sim::LevelSimInitData{memory_}, timing, memory_)};
    if (!built) {
        std::string errors;
        for (auto const& message : built.error()) {
            errors.append(message).push_back('\n');
        }
        return std::unexpected{errors_.add(ApplicationError::InitializeLevel, std::move(errors))};
    }

    std::optional<sim::LevelResult> outcome;
    ActiveLevel level{memory_, request, std::move(*built), outcome};
    auto result{capture_exceptions(
        errors_, [&] { return run_level_turns(level, outcome, mode, next_work); })};
    errors_.include_failure(result, capture_exceptions(errors_, [&]() -> ApplicationResult {
                                close_level(level, outcome);
                                return {};
                            }));
    return result;
}

auto Application::run_level_turns(ActiveLevel& level,
                                  std::optional<sim::LevelResult>& result,
                                  RunMode mode,
                                  std::size_t& next_work) -> ApplicationResult {
    menu_.open(MenuScreen::Closed);
    if (result) {
        return {};
    }

    if (settings_.application().start_levels_paused) {
        open_pause(level);
    } else {
        level.resume();
    }

    auto previous_input{Clock::now()};
    for (;;) {
        SANDBOX_PROFILE_SCOPE("Application::run_level_turns::frame");
        process_input(previous_input, &level);

        // Leave lifecycle commands for the session after this level is destroyed.
        while (next_work < work_.order.size()) {
            auto const item{work_.order[next_work]};
            switch (item.kind()) {
                case LoopControl::Navigate:
                case LoopControl::CloseSettingsPrompt:
                    dispatch_menu_work(item, &level);
                    break;
                case LoopControl::ReturnToMainMenu:
                    menu_.remember_level(level.simulation.level_metadata().id.value);
                    return {};
                case LoopControl::Quit:
                    if (mode == RunMode::ExitWhenReady) {
                        return std::unexpected{errors_.add(ApplicationError::InitializeLevel,
                                                           "Level startup was cancelled")};
                    }
                    return {};
                case LoopControl::Launch:
                    return {};
            }
            ++next_work;
        }
        work_.finish_batch();
        next_work = 0;

        if (level.options.control_context == levels::ControlContext::Player) {
            level.simulation.append_player_input(input_.ship_input());
        }

        auto const now{Clock::now()};
        auto const seconds{std::min(
            0.1,
            std::chrono::duration<double>{now - std::exchange(level.previous_frame, now)}.count())};
        result = level.simulation.advance(seconds);
        draw_menu();
        if (result || mode == RunMode::ExitWhenReady) {
            return {};
        }
    }
}

void Application::close_level(ActiveLevel& level, std::optional<sim::LevelResult> result) {
    if (!result) {
        result = level.simulation.stop_run(sim::RunOutcome::make_quit());
    }
    assert(result);

    if (auto score{bridge::make_level_score(level.simulation, *result)}) {
        if (auto saved{profiles_.append_score_record(*score)}; saved) {
            profile_browser_.invalidate();
        } else {
            show_error(ApplicationError::SaveScore, std::move(saved.error()));
        }
    }
}

/* **************************************** */
// Input and menu navigation
/* **************************************** */
void Application::dispatch_menu_work(ApplicationWork item, ActiveLevel* level) {
    if (item.kind() == LoopControl::CloseSettingsPrompt) {
        if (menu_.transaction() == SettingsTransaction::Closing) {
            menu_.close_settings_prompt(item.close_settings_prompt());
        }
        return;
    }

    auto const destination{item.navigate()};
    if (level && menu_.screen() == MenuScreen::Pause &&
        destination == MenuDestination::make_pause_item(host::PauseMenuItem::Resume)) {
        resume_from_pause(*level);
        return;
    }

    dispatch_navigation(destination);
}

void Application::process_input(Clock::time_point& previous_input, ActiveLevel* level) {
    SANDBOX_PROFILE_SCOPE("Application::process_input");
    auto const now{Clock::now()};
    auto const seconds{std::min(
        0.1, std::chrono::duration<double>{now - std::exchange(previous_input, now)}.count())};
    if (input_.poll().close_requested()) {
        work_.order.push_back(ApplicationWork::make_quit());
        return;
    }

    input_.synchronize(level ? level_route(*level) : menu_route(), menu_.input_mode());
    input_.map_pending_events();
    input_.repeat_navigation(seconds);

    if (menu_.screen() == MenuScreen::Main) {
        return;
    }

    for (std::size_t i{}; i < input_.commands().size(); ++i) {
        auto const command{input_.commands()[i]};
        switch (command.kind()) {
            case InputCommandKind::Action:
                if (level) {
                    handle_action(command.action(), *level);
                }
                break;
            case InputCommandKind::Capture:
                menu_.settings_draft().capture_binding(command.capture());
                break;
            case InputCommandKind::Navigation:
                dispatch_menu_command(command.navigation());
                break;
        }
    }
}

void Application::dispatch_menu_command(MenuCommand navigation) {
    auto& draft{menu_.settings_draft()};
    if (draft.binding_edit().prompt != BindingPrompt::Closed) {
        draft.navigate_binding(navigation);
        return;
    }

    if (menu_.screen() == MenuScreen::Pause &&
        (menu_.focus().kind == MenuTarget::Kind::PauseItem || navigation == MenuCommand::Back) &&
        !menu_.navigation_blocked()) {
        if (auto item{menu_.navigate_pause(navigation)}) {
            request_navigation(MenuDestination::make_pause_item(*item));
        }
    } else if (auto update{menu_.navigate(navigation, settings_.view(), {})}) {
        apply_menu(std::move(*update));
    }
}

auto Application::menu_route() const -> InputRoute {
    return {InputContext::Menu, menu_.screen() == MenuScreen::Pause && !menu_.navigation_blocked()};
}

auto Application::level_route(ActiveLevel const& level) const -> InputRoute {
    if (menu_.screen() != MenuScreen::Closed) {
        return menu_route();
    }

    switch (level.options.control_context) {
        case levels::ControlContext::Observer:
            return {InputContext::Observer};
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

void Application::handle_action(host::PlayerAction action, ActiveLevel& level) {
    using enum host::PlayerAction;
    switch (action) {
        case OpenPause:
            open_pause(level);
            break;
        case RequestResume:
            if (menu_.screen() == MenuScreen::Pause && !menu_.navigation_blocked()) {
                request_navigation(MenuDestination::make_pause_item(host::PauseMenuItem::Resume));
            }
            break;
    }
}

void Application::open_pause(ActiveLevel& level) {
    if (menu_.screen() != MenuScreen::Closed ||
        level.simulation.state() == sim::LevelState::Stopped) {
        return;
    }

    menu_.open(MenuScreen::Pause);
    if (level.simulation.requested_state() == sim::LevelState::Running) {
        level.simulation.pause();
    }
}

void Application::request_navigation(MenuDestination destination) {
    if (menu_.confirm_navigation(destination)) {
        return;
    }

    work_.order.push_back(ApplicationWork::make_navigate(destination));
}

void Application::dispatch_navigation(MenuDestination destination) {
    auto const screen{menu_.screen()};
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
            menu_.select(menu_.primary_target(settings_.view()));
            break;
        case LevelSelect:
            work_.order.push_back(ApplicationWork::make_return_to_main_menu());
            return;
        case Quit:
            work_.order.push_back(ApplicationWork::make_quit());
            return;
    }
}

void Application::open_menu_page(MainMenuItem page) {
    if (page == MainMenuItem::Quit) {
        work_.order.push_back(ApplicationWork::make_quit());
        return;
    }

    menu_.select_page(page);
}

void Application::resume_from_pause(ActiveLevel& level) {
    level.resume();
    menu_.open(MenuScreen::Closed);
}

void Application::apply_menu(MenuUpdate update) {
    if (update.operation != MenuOperation::Activate) {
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
        return;
    }
    using enum MenuControl;
    switch (target.control()) {
        case ReturnToLevels:
            work_.order.push_back(ApplicationWork::make_return_to_main_menu());
            break;
        case Launch: {
            auto const definitions{level_definitions()};
            auto const& selected_level{menu_.selected_level()};
            auto const entry{
                std::ranges::find_if(definitions, [&selected_level](auto const& candidate) {
                    return candidate.metadata().id.value == selected_level;
                })};
            auto const options{menu_.launch_options()};
            if (!options || (options->control_context != levels::ControlContext::Player &&
                             options->control_context != levels::ControlContext::Observer)) {
                return;
            }
            if (entry == definitions.end()) {
                show_error(ApplicationError::LoadLevel,
                           "The selected level is no longer available.");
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
            break;
    }
}

/* **************************************** */
// Preferences and display confirmation
/* **************************************** */
void Application::apply_preferences() {
    auto& draft{menu_.settings_draft()};
    auto const category{settings_category(menu_.page())};
    auto const transaction{menu_.transaction()};
    if (!category || transaction == SettingsTransaction::Saving || !draft.is_dirty()) {
        return;
    }
    auto const& values{draft.pending()};
    if (transaction != SettingsTransaction::ConfirmDisplay &&
        *category == GameSettingCategory::Video && draft.has_display_edits()) {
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
        return;
    }
    menu_.set_transaction(SettingsTransaction::Saving);
    if (*category == GameSettingCategory::Video) {
        endpoint_.apply_settings({host::PreferenceOperation::Save, values.video});
        return;
    }
    finish_preferences(*category, {host::PreferenceOperation::Save, {}});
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
}

void Application::finish_preferences(GameSettingCategory category,
                                     host::SettingsAppliedView reply) {
    auto& draft{menu_.settings_draft()};
    if (reply.operation == host::PreferenceOperation::Restore) {
        if (!reply.error.empty()) {
            show_error(ApplicationError::ApplySettings, std::string{reply.error});
        }
        return;
    }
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
        if (category == GameSettingCategory::Video) {
            endpoint_.apply_settings({host::PreferenceOperation::Restore, original.video});
        }
        std::println(stderr, "{}", errors_.message(result.error()));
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
        draft.begin(settings_.view().applied_values, settings_.view().defaults);
        work_.close_settings_prompt(menu_, SettingsPromptResult::Saved);
    }
}

void Application::show_error(ApplicationError reason, std::string message) {
    auto const error{errors_.add(reason, std::move(message))};
    std::println(stderr, "{}", errors_.message(error));
}

/* **************************************** */
// Level catalog
/* **************************************** */
void Application::publish_catalog() {
    auto const& scripts_directory{scripts_directory_};
    clear_levels();
    auto const catalog_path{paths::catalog(scripts_directory)};
    auto loaded{levels::authoring::DefinitionReader{}.read_root_file(sources_, catalog_path)};
    if (!loaded) {
        menu_.clear_catalog();
        auto const error{
            errors_.add(ApplicationError::LoadCatalog, levels::format_diagnostics(loaded.error()))};
        std::println(stderr, "{}", errors_.message(error));
        return;
    }

    auto rows{bridge::make_catalog_rows(
        *loaded, profiles_.active_records(), settings_.application().unlock_all_levels)};
    auto const count{static_cast<std::size_t>(
        std::ranges::count(rows.levels, true, &presentation::LevelListing::unlocked))};
    if (count > LevelIndex::invalid) {
        menu_.clear_catalog();
        auto const error{errors_.add(ApplicationError::LoadCatalog,
                                     "Too many unlocked levels (maximum 65535).")};
        std::println(stderr, "{}", errors_.message(error));
        return;
    }
    std::vector<CatalogControl> entries;
    auto& levels{loaded->levels};
    auto const level_count{levels.entries.size()};
    assert(rows.levels.size() == level_count);
    for (auto const& campaign : rows.campaigns) {
        for (auto const& id : campaign.level_ids) {
            auto const it{std::ranges::find_if(rows.levels, [&](auto const& row) {
                return row.metadata && row.metadata->id == id;
            })};
            if (it != rows.levels.end()) {
                entries.push_back({id.value, it->category, it->unlocked});
            }
        }
    }
    for (std::size_t i{}; i < level_count; ++i) {
        auto const& row{rows.levels[i]};
        if (!row.metadata) {
            auto const& entry{levels.entries[i]};
            auto const& path{row.source != s7::S7FileIndex::Invalid
                                 ? sources_.path(row.source)
                                 : levels.diagnostics[entry.index].front().source_path};
            entries.push_back({path_to_utf8(path), row.category, row.unlocked});
        } else if (!std::ranges::contains(entries, row.metadata->id.value, &CatalogControl::id)) {
            entries.push_back({row.metadata->id.value, row.category, row.unlocked});
        }
    }
    menu_.replace_catalog(std::move(entries), settings_.view());

    level_definitions_.reserve(count);
    for (std::size_t i{}; i < level_count; ++i) {
        auto const& row{rows.levels[i]};
        if (row.unlocked) {
            append_level(std::move(levels.definitions[levels.entries[i].index]));
        }
    }
}

void Application::clear_levels() {
    level_definitions_.clear();
    ++level_generation_;
}

auto Application::append_level(levels::LevelDefinition&& definition) -> LevelHandle {
    auto const index{level_definitions_.size()};
    assert(index < LevelIndex::invalid);
    level_definitions_.push_back(std::move(definition));
    return LevelHandle{static_cast<std::uint16_t>(index), level_generation_};
}

auto Application::resolve_level(LevelHandle handle) const
    -> std::expected<LevelIndex, std::string> {
    if (handle.generation() != level_generation_ || handle.index() >= level_definitions_.size()) {
        return std::unexpected{
            std::format("Invalid level index {} in generation {} (current generation {}).",
                        handle.index(),
                        handle.generation(),
                        level_generation_)};
    }
    return LevelIndex{handle.index()};
}

/* **************************************** */
// Profiles
/* **************************************** */
void Application::publish_profiles() {
    auto const profile_ids{profiles_.profile_ids()};
    auto const& active_profile_id{profiles_.active_profile_id()};
    menu_.replace_profiles(std::vector(std::from_range, profile_ids), active_profile_id);
    auto const& selected_profile_id{menu_.selected_profile_id()};
    if (!selected_profile_id.empty()) {
        if (auto report{profile_browser_.load_profile_report(profiles_, selected_profile_id)};
            !report) {
            std::println(stderr, "{}", report.error());
        }
    }
    std::vector<std::string> outcome_ids;
    if (auto const* report{profile_browser_.loaded_profile_report()};
        report && report->metadata.profile_id.ref() == selected_profile_id) {
        for (auto const& row : report->outcomes) {
            outcome_ids.push_back(row.outcome_id);
        }
    }
    menu_.replace_outcomes(std::move(outcome_ids));
}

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
            break;
        }
        case MenuControl::ActivateProfile:
            if (auto saved{profiles_.activate_profile(menu_.selected_profile_id())}; !saved) {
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
    } else if (result == Result::persistence_failed && action != MenuControl::ConfirmCreate) {
        auto const reason{action == MenuControl::RefreshProfiles ? ApplicationError::OpenProfiles
                                                                 : ApplicationError::SaveProfile};
        show_error(reason, std::move(detail));
    } else if (result == Result::persistence_failed) {
        auto const error{errors_.add(ApplicationError::SaveProfile, std::move(detail))};
        std::println(stderr, "{}", errors_.message(error));
    }
    publish_profiles();
}
}
