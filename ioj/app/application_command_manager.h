#pragma once

#include "app/application_command.h"
#include "app/launch_request.h"
#include <ioj/input/logical/actions.h>
#include <ioj/virtual_array.h>

#include <cstdint>

namespace ioj {
enum class MenuScreen : std::uint8_t { Main, Pause, Closed };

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
    void navigate(MainMenuItem page);

    // Outside requires a request output. Only Launch writes it.
    auto dispatch(DispatchContext context,
                  MenuScreen& screen,
                  MainMenuItem& page,
                  LaunchRequest* request) -> DispatchResult;

  private:
    VirtualArray<ApplicationCommand> commands_;
    VirtualArray<LaunchRequest> launches_;
};
}
