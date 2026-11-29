#pragma once

#include "player/engine.h"
#include "player/input/input_command.h"
#include "player/input/input_system.h"
#include "player/native_endpoint.h"
#include "player/window.h"
#include <ioj/levels/launch_options.h>
#include <ioj/levels/level_definition.h>
#include <ioj/memory/bump_resource.h>
#include <ioj/profiles/profile_manager.h>
#include <ioj/profiles/save_browser.h>
#include <ioj/settings/player_settings.h>

#include <chrono>
#include <expected>
#include <filesystem>
#include <string>
#include <variant>
#include <vector>

namespace ioj {
struct LevelControls;
namespace sim {
struct LevelSim;
}

enum class RunMode { Play, ExitWhenReady };

class Application {
  public:
    Application(Window window,
                PlayerSettings settings,
                profiles::ProfileManager profiles,
                std::filesystem::path scripts_directory,
                RunMode run_mode);
    Application(Application const&) = delete;
    Application(Application&&) = delete;
    auto operator=(Application const&) -> Application& = delete;
    auto operator=(Application&&) -> Application& = delete;
    auto run(std::wstring const& engine_command_line, std::filesystem::path const& level_path)
        -> ApplicationResult;
  private:
    enum class PresentationPhase {
        Starting,
        MainMenu,
        AwaitingWorld,
        Initializing,
        Presenting,
        Released,
        Returning
    };

    struct AvailableLevel {
        levels::LevelDefinition definition;
        std::filesystem::path source_path;
    };
    struct LaunchRequest {
        AvailableLevel level;
        levels::LaunchOptions options;
    };
    struct MainMenuRequest {
        std::string error;
    };
    enum class LoopControl { Continue, Quit, Ready, Resume, Completed };
    using LoopRequest = std::variant<LoopControl, LaunchRequest, MainMenuRequest>;
    using LoopResult = std::expected<LoopRequest, std::string>;

    struct Turn {
        host::UnrealMessages& incoming;
        std::chrono::steady_clock::time_point previous_input{std::chrono::steady_clock::now()};
        bool input_processed{};
    };

    auto play(std::filesystem::path const& level_path, host::UnrealMessages& incoming)
        -> ApplicationResult;
    auto run_menu(Turn& turn) -> LoopResult;
    auto run_level(LaunchRequest& request,
                   memory::BumpResource& arena,
                   Turn& turn,
                   bool direct_launch) -> LoopResult;
    auto play_level(LaunchRequest const& request, LevelControls& level, Turn& turn) -> LoopResult;
    auto tick(Turn& turn, LevelControls* level = nullptr) -> LoopResult;
    static auto is_control(LoopResult const& result, LoopControl control) -> bool;
    void apply_level_resume(LoopResult& next, LevelControls& level);
    static void collect_result(LoopResult& result, LoopResult next);
    auto stopped_result(LoopResult result) const -> ApplicationResult;
    auto consume_replies(host::UnrealMessages const& incoming,
                         LevelControls* level,
                         LoopResult result) -> LoopResult;
    auto finish_viewport(host::ViewportResult result) -> LoopResult;
    auto process_input(Turn& turn, auto current_route, auto dispatch) -> LoopResult;
    auto dispatch_menu_command(InputCommand command) -> LoopResult;
    auto dispatch_level_command(InputCommand command, LevelControls& level) -> LoopResult;
    auto menu_route() const -> InputRoute;
    auto level_route(LevelControls const& level) const -> InputRoute;
    auto handle_action(host::PlayerAction action, LevelControls& level) -> LoopResult;
    auto choose_pause(host::PauseMenuItem item) -> LoopResult;
    auto finish_leave(bool accepted) -> LoopResult;
    auto apply_menu(MenuUpdate update) -> LoopResult;
    void present_menu(MenuUpdate update);
    auto apply_preferences() -> LoopResult;
    void revert_display(host::ViewportOperation operation);
    auto finish_preferences(host::SettingsAppliedView reply) -> LoopResult;
    void publish_settings();
    void publish_catalog();
    void publish_profiles();
    void profile_action(MenuControl action);
    void open_main_menu(std::string error);
    void finish_level(sim::LevelSim& simulation, bool show_results);

    Window window_;
    PlayerSettings settings_;
    PlayerMenu menu_;
    profiles::ProfileManager profiles_;
    profiles::SaveGameBrowser profile_browser_;
    host::NativeEndpoint endpoint_;
    InputSystem input_;
    PresentationPhase phase_{PresentationPhase::Starting};
    std::filesystem::path scripts_directory_;
    std::vector<AvailableLevel> available_levels_;
    RunMode run_mode_;
};
}
