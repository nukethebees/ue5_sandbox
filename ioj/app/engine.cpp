#include "app/engine.h"

#include <ioj/settings/game_window_mode.h>
#include <ioj/settings/launch_display_mode.h>
#include <ioj/settings/screen_resolution.h>
#include <ioj/settings/window_display_settings.h>

#include <optional>
#include <utility>

namespace ioj {
auto initial_display(std::optional<LaunchDisplayMode> requested_mode,
                     std::optional<ScreenResolution> window_size,
                     WindowDisplaySettings saved) noexcept -> std::optional<WindowDisplaySettings> {
    if (!requested_mode) {
        return saved;
    }

    switch (*requested_mode) {
        case LaunchDisplayMode::Headless:
            return std::nullopt;
        case LaunchDisplayMode::Windowed:
            return WindowDisplaySettings{GameWindowMode::Windowed,
                                         window_size.value_or(saved.resolution)};
        case LaunchDisplayMode::Borderless:
            return WindowDisplaySettings{GameWindowMode::Borderless, {}};
    }

    std::unreachable();
}

}
