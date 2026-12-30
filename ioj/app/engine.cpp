#include "app/engine.h"

#include "app/windows/system.h"
#include <ioj/paths.h>
#include <ioj/require.h>
#include <ioj/settings/game_window_mode.h>
#include <ioj/settings/launch_display_mode.h>
#include <ioj/settings/screen_resolution.h>
#include <ioj/settings/window_display_settings.h>

#include <format>
#include <iterator>
#include <optional>
#include <string_view>
#include <utility>

namespace ioj {
auto engine_arguments(std::string_view project_directory,
                      LaunchDisplayMode mode,
                      std::string_view user_directory) noexcept -> std::wstring {
    FrameArray<char> buffer;
    auto const project{paths::join(project_directory, "Sandbox.uproject", buffer)};
    auto arguments{std::format(
        "\"{}\" /SpaceGame/Levels/GameRuntime -game -windowed -NoGamepad -nosound", project)};

    if (mode == LaunchDisplayMode::Headless) {
        arguments += " -RenderOffScreen -nullrhi -nosplash -unattended";
    }

    if (!user_directory.empty()) {
        std::format_to(std::back_inserter(arguments), " -UserDir=\"{}\"", user_directory);
    }

    require(std::in_range<int>(arguments.size()), "Unreal command line is too long");
    auto const length{static_cast<int>(arguments.size())};
    std::wstring wide(arguments.size(), L'\0');
    auto const written{
        MultiByteToWideChar(CP_UTF8, 0, arguments.data(), length, wide.data(), length)};
    require(written > 0, "Could not convert Unreal command line to UTF-16");
    wide.resize(static_cast<std::size_t>(written));
    return wide;
}

auto initial_display(std::optional<LaunchDisplayMode> requested_mode,
                     std::optional<ScreenResolution> window_size,
                     WindowDisplaySettings saved) -> std::optional<WindowDisplaySettings> {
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
