#include "player/engine.h"

#include <ioj/paths.h>
#include <ioj/settings/game_window_mode.h>
#include <ioj/settings/launch_display_mode.h>
#include <ioj/settings/screen_resolution.h>
#include <ioj/settings/window_display_settings.h>

#include <filesystem>
#include <format>
#include <iterator>
#include <optional>
#include <utility>

namespace ioj {
auto engine_arguments(std::filesystem::path const& project_directory,
                      LaunchDisplayMode mode,
                      std::filesystem::path const& user_directory) -> std::wstring {
    auto const project{paths::project_file(project_directory)};
    auto arguments{std::format(L"\"{}\" /SpaceGame/Levels/MainMenu -game -windowed -NoGamepad",
                               project.native())};

    if (mode == LaunchDisplayMode::Headless) {
        arguments += L" -RenderOffScreen -nullrhi -nosound -nosplash -unattended";
    } else {
        arguments += L" -UELibraryWindowActivation";
    }

    if (!user_directory.empty()) {
        std::format_to(std::back_inserter(arguments), L" -UserDir=\"{}\"", user_directory.native());
    }

    return arguments;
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
