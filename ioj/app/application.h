#pragma once

#include "app/application_command.h"
#include "app/application_command_manager.h"
#include "app/application_errors.h"
#include "app/launch_request.h"
#include "app/menu_ui.h"
#include "app/run_mode.h"
#include "app/window.h"
#include <ioj/audio.h>
#include <ioj/input/input_actions.h>
#include <ioj/input/input_system.h>
#include <ioj/input/logical/actions.h>
#include <ioj/input/physical/physical_input_system.h>
#include <ioj/levels/control_context.h>
#include <ioj/levels/launch_options.h>
#include <ioj/levels/level_definition.h>
#include <ioj/presentation/level_presentation_systems.h>
#include <ioj/s7/sources.h>
#include <ioj/settings/player_settings.h>
#include <ioj/sim/levels/level_sim.h>
#include <ioj/strings.h>
#include <ioj/virtual_array.h>

#include <chrono>
#include <cstdint>

namespace ioj {
struct CliArgs;

class Application {
  public:
    Application(ApplicationErrors& errors,
                Window window,
                s7::S7Sources sources,
                PlayerSettings settings,
                RunMode run_mode);
    Application(Application const&) = delete;
    Application(Application&&) = delete;
    auto operator=(Application const&) -> Application& = delete;
    auto operator=(Application&&) -> Application& = delete;
    void run(CliArgs const& args, Strings& strings);
  private:
    void run_application_session(CliArgs const& args, Strings& strings);
    void start_presentation();
    void run_main_menu(std::chrono::steady_clock::time_point& previous_input);
    void run_level_editor(std::chrono::steady_clock::time_point& previous_input);
    auto present_menu_frame(DispatchContext context) -> DispatchResult;
    void queue_direct_launch(CliArgs const& args, Strings& strings);
    void draw_menu();
    void run_level_session(LaunchRequest request,
                           std::chrono::steady_clock::time_point& previous_input);
    auto dispatch_commands(DispatchContext context, LaunchRequest* request) -> DispatchResult;
    void process_input(double seconds,
                       sim::LevelSim* simulation,
                       presentation::LevelPresentationSystems* presentation,
                       levels::ControlContext context);
    void navigate_pause(MenuCommand navigation, sim::LevelSim& simulation);
    auto level_route(sim::LevelSim const& simulation, levels::ControlContext context) const
        -> InputRoute;
    void handle_action(host::PlayerAction action, sim::LevelSim& simulation);
    auto append_level(levels::LevelDefinition&& definition, s7::S7FileIndex source) -> LevelHandle;
    auto resolve_level(LevelHandle handle) const -> LevelIndex;

    ApplicationErrors& errors_;
    ApplicationCommandManager commands_;
    Window window_;
    s7::S7Sources sources_;
    PlayerSettings settings_;
    MenuScreen screen_{MenuScreen::Closed};
    MainMenuItem page_{MainMenuItem::SelectLevel};
    host::PauseMenuItem pause_item_{host::PauseMenuItem::Resume};
    MenuUi menu_ui_;
    PhysicalInputSystem devices_;
    InputSystem input_;
    Audio audio_;
    VirtualArray<levels::LevelDefinition> level_definitions_;
    VirtualArray<s7::S7FileIndex> level_sources_;
    RunMode run_mode_;
};
}
