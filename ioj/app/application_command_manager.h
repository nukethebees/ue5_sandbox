#pragma once

#include "app/application_command.h"
#include "app/launch_request.h"
#include <ioj/menu/menu_destination.h>
#include <ioj/sim/levels/level_sim.h>
#include <ioj/virtual_array.h>

#include <chrono>
#include <cstdint>

namespace ioj {
class MainMenu;
class PlayerSettings;

enum class DispatchResult : std::uint8_t {
    Continue,
    Leave,
    Launch,
    ToggleFullscreen,
    SynchronizeResize
};
enum class DispatchContext : std::uint8_t { Menu, Editor, Game, Outside };

class ApplicationCommandManager {
  public:
    auto empty() const noexcept -> bool;
    void launch(LaunchRequest request);
    void return_to_main_menu();
    void quit();
    void toggle_fullscreen();
    void synchronize_resize();
    void navigate(MenuDestination destination);
    void close_settings_prompt(MainMenu& menu, SettingsPromptResult result);

    // Game supplies both simulation and previous_frame. Other contexts supply neither.
    // Outside requires a request output. Only Launch writes it.
    auto dispatch(DispatchContext context,
                  MainMenu& menu,
                  PlayerSettings const& settings,
                  sim::LevelSim* simulation,
                  std::chrono::steady_clock::time_point* previous_frame,
                  bool presenting,
                  LaunchRequest* request) -> DispatchResult;

  private:
    void dispatch_navigation(MenuDestination destination,
                             MainMenu& menu,
                             PlayerSettings const& settings,
                             sim::LevelSim* simulation,
                             std::chrono::steady_clock::time_point* previous_frame,
                             bool presenting);

    VirtualArray<ApplicationCommand> commands_;
    VirtualArray<LaunchRequest> launches_;
};
}
