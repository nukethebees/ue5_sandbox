#pragma once

#include "app/application_errors.h"
#include "app/application_queue.h"
#include "app/application_work.h"
#include "app/frame_timings.h"
#include "app/input/input_system.h"
#include "app/launch_request.h"
#include "app/menu_ui.h"
#include "app/renderer.h"
#include "app/run_mode.h"
#include "app/window.h"
#include <ioj/audio.h>
#include <ioj/input/input_actions.h>
#include <ioj/input/logical/actions.h>
#include <ioj/levels/level_definition.h>
#include <ioj/menu/main_menu.h>
#include <ioj/menu/menu_destination.h>
#include <ioj/profiles/profile_manager.h>
#include <ioj/profiles/save_browser.h>
#include <ioj/s7/sources.h>
#include <ioj/settings/player_settings.h>
#include <ioj/sim/levels/level_result.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory_resource>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace ioj {
struct ActiveLevel;
struct CliArgs;

class Application {
  public:
    Application(ApplicationErrors& errors,
                std::pmr::memory_resource& memory,
                Window window,
                s7::S7Sources sources,
                PlayerSettings settings,
                profiles::ProfileManager profiles,
                std::filesystem::path scripts_directory);
    ~Application();
    Application(Application const&) = delete;
    Application(Application&&) = delete;
    auto operator=(Application const&) -> Application& = delete;
    auto operator=(Application&&) -> Application& = delete;
    auto run(CliArgs const& args, std::filesystem::path const& executable_directory)
        -> ApplicationResult;

  private:
    using Clock = std::chrono::steady_clock;

    auto queue_direct_launch(CliArgs const& args) -> ApplicationResult;
    auto run_level_session(LaunchRequest request, RunMode mode, std::size_t& next_work)
        -> ApplicationResult;
    auto run_level_turns(ActiveLevel& level,
                         std::optional<sim::LevelResult>& result,
                         RunMode mode,
                         std::size_t& next_work) -> ApplicationResult;
    void close_level(ActiveLevel& level, std::optional<sim::LevelResult> result);
    auto draw_frame(ActiveLevel const* level, FrameTimings& sample) -> FrameResult;
    void reset_frame_timings();
    void record_submission(FrameTimings& sample);
    void process_input(Clock::time_point& previous_input, ActiveLevel* level);
    void dispatch_menu_work(ApplicationWork item, ActiveLevel* level);
    void dispatch_menu_command(MenuCommand navigation);
    auto menu_route() const -> InputRoute;
    auto level_route(ActiveLevel const& level) const -> InputRoute;
    void handle_action(host::PlayerAction action, ActiveLevel& level);
    void open_pause(ActiveLevel& level);
    void request_navigation(MenuDestination destination);
    void dispatch_navigation(MenuDestination destination);
    void open_menu_page(MainMenuItem page);
    void resume_from_pause(ActiveLevel& level);
    void apply_menu(MenuUpdate update);
    void apply_preferences();
    void show_error(ApplicationError reason, std::string message);
    void publish_catalog();
    void clear_levels();
    auto append_level(levels::LevelDefinition&& definition) -> LevelHandle;
    auto resolve_level(LevelHandle handle) const -> std::expected<LevelIndex, std::string>;
    auto level_definitions() const -> std::span<levels::LevelDefinition const> {
        return level_definitions_;
    }
    void publish_profiles();
    void profile_action(MenuControl action);

    ApplicationErrors& errors_;
    std::pmr::memory_resource& memory_;
    ApplicationQueue work_;
    Window window_;
    Renderer renderer_;
    s7::S7Sources sources_;
    PlayerSettings settings_;
    MainMenu menu_;
    MenuUi menu_ui_;
    profiles::ProfileManager profiles_;
    profiles::SaveGameBrowser profile_browser_;
    InputSystem input_;
    Audio audio_;
    std::filesystem::path scripts_directory_;
    std::pmr::vector<levels::LevelDefinition> level_definitions_;
    std::uint16_t level_generation_{};

    FrameTimingWindow timing_window_{};
    FrameTimings average_timings_{};
    Clock::time_point previous_submission_{};
    std::uint64_t first_submission_{};
};
}
