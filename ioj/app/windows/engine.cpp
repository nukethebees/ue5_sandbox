#include "player/engine.h"

#include "player/native_endpoint.h"
#include "player/window.h"
#include "player/windows/system.h"
#include "player/windows/window.h"
#include <ioj/host/game_host_api.h>

#include <expected>
#include <format>
#include <string>

namespace ioj {
auto start_engine(Window& window,
                  std::wstring const& arguments,
                  LaunchDisplayMode mode,
                  host::NativeEndpoint& endpoint,
                  host::UnrealMessages& incoming) -> PlatformResult {
    if (mode != LaunchDisplayMode::Headless) {
        if (auto result{connect_unreal_window(window)}; !result) {
            return result;
        }
    }
    auto const status{IojPlayer_Start(GetModuleHandleW(nullptr),
                                      native_handle(window.sdl_window()),
                                      arguments.c_str(),
                                      endpoint.messages(),
                                      incoming)};
    endpoint.clear();
    if (status != 0) {
        disconnect_unreal_window(window.sdl_window());
        return std::unexpected{std::format("Engine initialization failed ({})", status)};
    }
    return {};
}

auto tick_engine(host::NativeEndpoint& endpoint, host::UnrealMessages& incoming) -> PlatformResult {
    auto const status{IojPlayer_Tick(endpoint.messages(), incoming)};
    endpoint.clear();
    if (status != 0) {
        return std::unexpected{std::format("Engine tick failed ({})", status)};
    }
    return {};
}

auto shutdown_engine(Window& window, host::NativeEndpoint& endpoint, host::UnrealMessages& incoming)
    -> PlatformResult {
    window.queue_activations(endpoint);
    disconnect_unreal_window(window.sdl_window());
    auto const status{IojPlayer_Shutdown(endpoint.messages(), incoming)};
    endpoint.clear();
    if (status != 0) {
        return std::unexpected{std::format("Game exited with an error ({})", status)};
    }
    return {};
}
}
