#pragma once

#include "app/application_command.h"
#include <ioj/input/logical/actions.h>
#include <ioj/virtual_array.h>

#include <cassert>
#include <cstdint>

namespace ioj {
enum class DispatchResult : std::uint8_t {
    Quit,
    Continue,
};

class ApplicationCommandManager {
  public:
    auto remaining_commands() const noexcept -> std::span<ApplicationCommand const> {
        return std::span{commands_}.subspan(idx_);
    }
    void consume(std::uint32_t const n) noexcept {
        idx_ += n;
        assert(idx_ <= commands_.size());
    }

    auto empty() const noexcept -> bool;
    void quit() noexcept;
    void toggle_fullscreen() noexcept;
    void synchronize_resize() noexcept;
  private:
    std::uint32_t idx_{0};
    VirtualArray<ApplicationCommand> commands_;
};
}
