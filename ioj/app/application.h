#pragma once

#include "app/application_command.h"
#include "app/application_command_manager.h"
#include "app/application_errors.h"
#include "app/launch_request.h"
#include "app/menu_ui.h"
#include "app/run_mode.h"
#include "app/window.h"
#include <ioj/audio.h>
#include <ioj/file_manager.h>
#include <ioj/input/input_system.h>
#include <ioj/input/logical/actions.h>
#include <ioj/input/physical/physical_input_system.h>
#include <ioj/levels/authoring/definition_reader.h>
#include <ioj/levels/control_context.h>
#include <ioj/levels/launch_options.h>
#include <ioj/levels/level_definition.h>
#include <ioj/menu/main_menu.h>
#include <ioj/presentation/level_presentation_systems.h>
#include <ioj/profiles/profile_manager.h>
#include <ioj/profiles/save_browser.h>
#include <ioj/s7/sources.h>
#include <ioj/settings/player_settings.h>
#include <ioj/sim/levels/level_sim.h>
#include <ioj/virtual_array.h>

#include <chrono>
#include <cstdint>
#include <memory>
#include <memory_resource>
#include <span>
#include <string>
#include <string_view>

namespace ioj {
struct CliArgs;

class Application {
  public:
    Application(ApplicationErrors& errors,
                std::pmr::memory_resource& memory,
                Window window,
                s7::S7Sources sources,
                PlayerSettings settings,
                ProfileManager profiles,
                std::string_view scripts_directory,
                std::string_view settings_path,
                std::string_view position_path,
                RunMode run_mode);
    Application(Application const&) = delete;
    Application(Application&&) = delete;
    auto operator=(Application const&) -> Application& = delete;
    auto operator=(Application&&) -> Application& = delete;
    void run(CliArgs const& args);
  private:
    void run_application_session(CliArgs const& args);
    void start_presentation();
    void run_main_menu(std::chrono::steady_clock::time_point& previous_input);
    void run_level_editor(std::chrono::steady_clock::time_point& previous_input);
    auto present_menu_frame(DispatchContext context) -> DispatchResult;
    void queue_direct_launch(CliArgs const& args);
    void draw_menu();
    void run_level_session(LaunchRequest request,
                           std::chrono::steady_clock::time_point& previous_input);
    auto dispatch_commands(DispatchContext context,
                           sim::LevelSim* simulation,
                           std::chrono::steady_clock::time_point* previous_frame,
                           LaunchRequest* request) -> DispatchResult;
    void process_input(double seconds,
                       sim::LevelSim* simulation,
                       presentation::LevelPresentationSystems* presentation,
                       levels::ControlContext context,
                       std::chrono::steady_clock::time_point* previous_frame);
    void dispatch_menu_command(MenuCommand navigation);
    auto menu_route() const -> InputRoute;
    auto level_route(sim::LevelSim const& simulation, levels::ControlContext context) const
        -> InputRoute;
    void handle_action(host::PlayerAction action,
                       sim::LevelSim& simulation,
                       std::chrono::steady_clock::time_point& previous_frame);
    void open_pause(sim::LevelSim& simulation);
    void apply_menu(MenuUpdate update);
    void apply_preferences();
    void publish_catalog();
    void clear_levels();
    auto append_level(levels::LevelDefinition&& definition, s7::S7FileIndex source) -> LevelHandle;
    auto resolve_level(LevelHandle handle) const -> LevelIndex;
    auto level_definitions() const -> std::span<levels::LevelDefinition const> {
        return level_definitions_;
    }
    void publish_profiles();
    void profile_action(MenuControl action);

    ApplicationErrors& errors_;
    std::pmr::memory_resource& memory_;
    ApplicationCommandManager commands_;
    Window window_;
    s7::S7Sources sources_;
    PlayerSettings settings_;
    MainMenu menu_;
    MenuUi menu_ui_;
    ProfileManager profiles_;
    SaveGameBrowser profile_browser_;
    PhysicalInputSystem devices_;
    InputSystem input_;
    Audio audio_;
    FileManager files_;
    FileId scripts_directory_;
    FileId settings_path_;
    FileId position_path_;
    VirtualArray<levels::LevelDefinition> level_definitions_;
    VirtualArray<s7::S7FileIndex> level_sources_;
    std::uint16_t level_generation_{};
    RunMode run_mode_;
};
}
