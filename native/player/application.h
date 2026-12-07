#pragma once

#include "player/application_errors.h"
#include "player/application_queue.h"
#include "player/application_work.h"
#include "player/engine.h"
#include "player/input/input_system.h"
#include "player/native_endpoint.h"
#include "player/run_mode.h"
#include "player/window.h"
#if !IOJ_SHIPPING
#include "player/diagnostics_window.h"
#endif
#include <ioj/input/input_command.h>
#include <ioj/levels/authoring/definition_reader.h>
#include <ioj/levels/launch_options.h>
#include <ioj/levels/level_definition.h>
#include <ioj/menu/menu_destination.h>
#include <ioj/profiles/profile_manager.h>
#include <ioj/profiles/save_browser.h>
#include <ioj/settings/player_settings.h>
#include <ioj/sim/levels/level_result.h>
#include <ioj/vector.h>

#include <chrono>
#include <expected>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace ioj {
struct DirectLevelLaunch;
struct LevelControls;
class StartupTimings;
namespace sim {
struct LevelSim;
}

class Application {
  public:
    Application(ApplicationErrors& errors,
                Window window,
                PlayerSettings settings,
                profiles::ProfileManager profiles,
                std::filesystem::path scripts_directory,
                std::filesystem::path user_config_directory,
                std::unique_ptr<levels::authoring::CatalogReadResult> initial_catalog,
                RunMode run_mode);
    Application(Application const&) = delete;
    Application(Application&&) = delete;
    auto operator=(Application const&) -> Application& = delete;
    auto operator=(Application&&) -> Application& = delete;
    auto run(std::wstring const& engine_command_line,
             DirectLevelLaunch const& direct_level,
             StartupTimings& timings) -> ApplicationResult;
  private:
    static constexpr std::chrono::minutes readiness_timeout{2};

    struct ActiveLevel;
    struct PlayState;

    enum class PresentationPhase {
        Starting,
        MainMenu,
        AwaitingWorld,
        Initializing,
        Presenting,
        Released,
        Returning
    };

    auto play(DirectLevelLaunch const& direct_level,
              host::UnrealMessages& incoming,
              StartupTimings& timings) -> ApplicationResult;
    auto run_turns(PlayState& state,
                   DirectLevelLaunch const& direct_level,
                   host::UnrealMessages& incoming,
                   StartupTimings& timings) -> ApplicationResult;
    auto start_presentation() -> ApplicationResult;
    auto queue_direct_launch(DirectLevelLaunch const& direct_level) -> ApplicationResult;
    auto check_readiness(PlayState& state) -> ApplicationResult;
    auto recover_to_main_menu(PlayState& state, ErrorHandle error) -> ApplicationResult;
    auto dispatch_work(PlayState& state, bool dispatch_completion)
        -> std::expected<bool, ErrorHandle>;
    auto start_level(PlayState& state, LaunchRequest request) -> ApplicationResult;
    void close_level(PlayState& state,
                     std::optional<sim::LevelResult> completed,
                     ApplicationResult& result);
    void prepare_level_frame(ActiveLevel& level,
                             std::optional<Vector3d> observer_position,
                             double* simulation_ms);
#if !IOJ_SHIPPING
    void show_diagnostics(bool focus);
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-union"
#endif
    static auto SDLCALL filter_diagnostics_event(void* application, SDL_Event* event) -> bool;
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
#endif
    auto consume_replies(host::UnrealMessages const& incoming,
                         LevelControls* level,
                         std::optional<Vector3d>& observer_position) -> ApplicationResult;
    auto finish_viewport(host::ViewportResult result) -> ApplicationResult;
    auto process_input(std::chrono::steady_clock::time_point& previous_input, LevelControls* level)
        -> ApplicationResult;
    void dispatch_menu_command(InputCommand command, LevelControls* level);
    void dispatch_level_command(InputCommand command, LevelControls& level);
    auto menu_route() const -> InputRoute;
    auto level_route(LevelControls const& level) const -> InputRoute;
    void handle_action(host::PlayerAction action, LevelControls& level);
    void request_navigation(MenuDestination destination, LevelControls* level);
    void navigate_to(MenuDestination destination, LevelControls* level);
    void apply_menu(MenuUpdate update, LevelControls* level);
    void present_menu(MenuUpdate update);
    void apply_preferences();
    void revert_display(host::ViewportOperation operation);
    void finish_preferences(host::SettingsAppliedView reply);
    void show_error(ApplicationError reason, std::string message);
    void publish_settings();
    void publish_catalog();
    void publish_profiles();
    void profile_action(MenuControl action);
    auto open_main_menu(PlayState& state, std::string error = {}) -> ApplicationResult;
    void finish_level(sim::LevelSim& simulation,
                      sim::LevelResult const& result,
                      bool show_results,
                      ApplicationResult& play_result);

    ApplicationErrors& errors_;
    ApplicationQueue work_;
    Window window_;
    PlayerSettings settings_;
    PlayerMenu menu_;
    profiles::ProfileManager profiles_;
    profiles::SaveGameBrowser profile_browser_;
    host::NativeEndpoint endpoint_;
    InputSystem input_;
    PresentationPhase phase_{PresentationPhase::Starting};
    std::chrono::steady_clock::time_point readiness_deadline_{};
    std::filesystem::path scripts_directory_;
    std::filesystem::path user_config_directory_;
#if !IOJ_SHIPPING
    DiagnosticsWindow diagnostics_;
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-bool-member"
#endif
    bool diagnostics_available_{};
    bool show_diagnostics_on_launch_{true};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
#endif
    std::unique_ptr<levels::authoring::CatalogReadResult> initial_catalog_;
    std::vector<AvailableLevel> available_levels_;
    RunMode run_mode_;
};
}
