#pragma once

#include "app/application_command.h"
#include <ioj/duration.h>
#include <ioj/input/logical/actions.h>
#include <ioj/levels/launch_options.h>
#include <ioj/string_id.h>
#include <ioj/virtual_array.h>

#include <cassert>
#include <cstdint>
#include <span>

namespace ioj {
struct LaunchRequest {
    StringId level_path;
    levels::LaunchOptions options;
    Duration duration{};
};

class ApplicationCommandManager {
  public:
    auto remaining_commands() const noexcept -> std::span<ApplicationCommand const> {
        return std::span{commands_}.subspan(idx_);
    }
    auto launch_requests() const noexcept -> std::span<LaunchRequest const> {
        return launch_requests_;
    }
    void consume(std::uint32_t const n) noexcept {
        idx_ += n;
        assert(idx_ <= commands_.size());
    }
    auto have_outstanding_commands() const noexcept -> bool { return idx_ < commands_.size(); }

    auto empty() const noexcept -> bool;
    void quit() noexcept;
    void toggle_fullscreen() noexcept;
    void synchronize_resize() noexcept;
    void add_command(LaunchRequest request) noexcept;
  private:
    std::uint32_t idx_{0};
    VirtualArray<ApplicationCommand> commands_;
    VirtualArray<LaunchRequest> launch_requests_;
};
}
