#pragma once

#include "app/application_command.h"
#include <ioj/input/logical/actions.h>
#include <ioj/virtual_array.h>

#include <cstdint>

namespace ioj {
enum class DispatchResult : std::uint8_t {
    Quit,
    Continue,
};

class ApplicationCommandManager {
  public:
    auto empty() const noexcept -> bool;
    void quit();
    void toggle_fullscreen();
    void synchronize_resize();

    // Outside requires a request output. Only Launch writes it.
    auto dispatch() -> DispatchResult;

  private:
    std::uint32_t idx_{0};
    VirtualArray<ApplicationCommand> commands_;
};
}
