#pragma once

#include "app/application_command.h"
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
    void quit();
    void toggle_fullscreen();
    void synchronize_resize();

    // Outside requires a request output. Only Launch writes it.
    auto dispatch(DispatchContext context) -> DispatchResult;

  private:
    VirtualArray<ApplicationCommand> commands_;
};
}
