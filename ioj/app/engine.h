#pragma once

#include <ioj/frame_array.h>
#include <ioj/settings/launch_display_mode.h>
#include <ioj/settings/screen_resolution.h>
#include <ioj/settings/window_display_settings.h>

#include <expected>
#include <optional>
#include <string>
#include <string_view>

namespace ioj {
inline constexpr ScreenResolution startup_size{1280, 720};

using PlatformResult = std::expected<void, std::string>;
using FilesystemPathResult = std::expected<std::string_view, std::string>;

auto local_app_data(FrameArray<char>& output) noexcept -> FilesystemPathResult;

auto initial_display(std::optional<LaunchDisplayMode> requested_mode,
                     std::optional<ScreenResolution> window_size,
                     WindowDisplaySettings saved) noexcept -> std::optional<WindowDisplaySettings>;
}
