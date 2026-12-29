#pragma once

#include "app/application_command.h"
#include "app/application_error.h"
#include "app/launch_request.h"
#include "app/run_mode.h"
#include <ioj/menu/menu_destination.h>
#include <ioj/virtual_array.h>

#include <cstdint>
#include <expected>

namespace ioj {
struct ActiveLevel;
class ApplicationErrors;
class MainMenu;
class PlayerSettings;

enum class DispatchResult : std::uint8_t {
    Continue,
    Leave,
    Launch,
    ToggleFullscreen,
    SynchronizeResize
};
enum class DispatchContext : std::uint8_t { Menu, Editor, Game, Benchmark, Outside };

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

    // Outside requires a request output. Only Launch writes it.
    auto dispatch(DispatchContext context,
                  MainMenu& menu,
                  PlayerSettings const& settings,
                  ApplicationErrors& errors,
                  RunMode mode,
                  ActiveLevel* level,
                  bool presenting,
                  LaunchRequest* request) -> std::expected<DispatchResult, ErrorHandle>;

  private:
    void dispatch_navigation(MenuDestination destination,
                             MainMenu& menu,
                             PlayerSettings const& settings,
                             ActiveLevel* level,
                             bool presenting);

    VirtualArray<ApplicationCommand> commands_;
    VirtualArray<LaunchRequest> launches_;
};
}
