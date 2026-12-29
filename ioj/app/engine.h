#pragma once

#include <ioj/host/message_views.h>
#include <ioj/settings/launch_display_mode.h>
#include <ioj/settings/screen_resolution.h>
#include <ioj/settings/window_display_settings.h>

#include <expected>
#include <filesystem>
#include <optional>
#include <string>

namespace ioj {
class Window;
namespace host {
struct IojToUnrealMessages;
}

inline constexpr ScreenResolution startup_size{1280, 720};

using PlatformResult = std::expected<void, std::string>;
using FilesystemPathResult = std::expected<std::filesystem::path, std::string>;

auto local_app_data() -> FilesystemPathResult;

auto engine_arguments(std::filesystem::path const& project_directory,
                      LaunchDisplayMode mode,
                      std::filesystem::path const& user_directory) -> std::wstring;
auto initial_display(std::optional<LaunchDisplayMode> requested_mode,
                     std::optional<ScreenResolution> window_size,
                     WindowDisplaySettings saved) -> std::optional<WindowDisplaySettings>;

auto start_engine(Window& window,
                  std::wstring const& arguments,
                  LaunchDisplayMode mode,
                  host::IojToUnrealMessages& ioj_to_unreal,
                  host::UnrealToIojMessagesView& incoming) -> PlatformResult;

auto shutdown_engine(Window& window,
                     host::IojToUnrealMessages& ioj_to_unreal,
                     host::UnrealToIojMessagesView& incoming) -> PlatformResult;
auto tick_engine(host::IojToUnrealMessages& ioj_to_unreal,
                 ImDrawData* menu,
                 host::UnrealToIojMessagesView& incoming) -> PlatformResult;
}
