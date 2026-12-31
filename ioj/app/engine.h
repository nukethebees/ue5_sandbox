#pragma once

#include <ioj/settings/launch_display_mode.h>
#include <ioj/settings/screen_resolution.h>
#include <ioj/settings/window_display_settings.h>

#include <optional>

namespace ioj {
inline constexpr ScreenResolution startup_size{1280, 720};

auto initial_display(std::optional<LaunchDisplayMode> requested_mode,
                     std::optional<ScreenResolution> window_size,
                     WindowDisplaySettings saved) noexcept -> std::optional<WindowDisplaySettings>;
}
