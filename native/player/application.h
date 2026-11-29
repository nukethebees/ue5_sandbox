#pragma once

#include "player/engine.h"
#include "player/input/input_system.h"
#include "player/loaded_level.h"
#include "player/native_endpoint.h"
#include "player/window.h"
#include <ioj/levels/level_definition.h>
#include <ioj/profiles/profile_manager.h>
#include <ioj/profiles/save_browser.h>
#include <ioj/settings/player_settings.h>

#include <expected>
#include <filesystem>
#include <string>
#include <vector>

namespace ioj {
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
    enum class LoopControl { Continue, Quit };
    using LoopResult = std::expected<LoopControl, std::string>;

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
    auto play(std::filesystem::path const& level_path) -> ApplicationResult;
    static void collect_result(LoopResult& batch, LoopResult next);
    auto stopped_result(LoopResult result) const -> ApplicationResult;
    auto consume_replies() -> LoopResult;
    auto process_input(double seconds) -> LoopResult;
    auto consume_commands() -> LoopResult;
    auto route() const -> InputRoute;
    auto handle_action(host::PlayerAction action) -> LoopResult;
    auto choose_pause(host::PauseMenuItem item) -> LoopResult;
    auto finish_leave(bool accepted) -> LoopResult;
    auto apply_menu(MenuUpdate update) -> LoopResult;
    void present_menu(MenuUpdate update);
    auto apply_preferences() -> LoopResult;
    void revert_display();
    auto finish_preferences(host::SettingsAppliedView reply) -> LoopResult;
    void publish_settings();
    void publish_catalog();
    void publish_profiles();
    void profile_action(MenuControl action);
    auto return_to_menu(std::string error = {}) -> LoopResult;
    auto launch_level(std::filesystem::path const& path) -> ApplicationResult;
    auto launch_level(levels::LevelDefinition const& definition,
                      std::string source_path,
                      levels::LaunchOptions options) -> ApplicationResult;
    void unload_level(sim::RunEndReason reason, bool show_results);

    Window window_;
    LevelStorage storage_;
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
