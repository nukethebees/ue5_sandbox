#pragma once

#include <ioj/frame_array.h>
#include <ioj/host/message_views.h>
#include <ioj/settings/launch_display_mode.h>
#include <ioj/settings/screen_resolution.h>
#include <ioj/settings/window_display_settings.h>

#include <expected>
#include <optional>
#include <string>
#include <string_view>

namespace ioj {
class Window;
namespace host {
struct IojToUnrealMessages;
}

inline constexpr ScreenResolution startup_size{1280, 720};

using PlatformResult = std::expected<void, std::string>;
using FilesystemPathResult = std::expected<std::string_view, std::string>;

auto local_app_data(FrameArray<char>& output) noexcept -> FilesystemPathResult;

auto engine_arguments(std::string_view project_directory,
                      LaunchDisplayMode mode,
                      std::string_view user_directory) noexcept -> std::wstring;
auto initial_display(std::optional<LaunchDisplayMode> requested_mode,
                     std::optional<ScreenResolution> window_size,
                     WindowDisplaySettings saved) -> std::optional<WindowDisplaySettings>;

auto start_engine(Window& window,
                  std::wstring const& arguments,
                  host::IojToUnrealMessages& ioj_to_unreal,
                  host::UnrealToIojMessagesView& incoming) -> PlatformResult;

auto shutdown_engine(host::IojToUnrealMessages& ioj_to_unreal,
                     host::UnrealToIojMessagesView& incoming) -> PlatformResult;
auto tick_engine(host::IojToUnrealMessages& ioj_to_unreal,
                 ImDrawData* menu,
                 host::UnrealToIojMessagesView& incoming) -> PlatformResult;
}
