#include "app/engine.h"

#include "app/ioj_to_unreal_messages.h"
#include "app/window.h"
#include "app/windows/system.h"
#include <ioj/host/game_host_api.h>
#include <ioj/host/message_views.h>
#include <ioj/profiling/scope.h>

#include <SDL3/SDL_properties.h>
#include <SDL3/SDL_video.h>

#include <expected>
#include <format>
#include <string>

namespace ioj {
namespace {
auto native_handle(SDL_Window* window) -> HWND {
    return static_cast<HWND>(SDL_GetPointerProperty(
        SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
}
}

auto start_engine(Window& window,
                  std::wstring const& arguments,
                  host::IojToUnrealMessages& ioj_to_unreal,
                  host::UnrealToIojMessagesView& incoming) -> PlatformResult {
    IOJ_PROFILE_SCOPE("start_engine");
    auto const status{IojGame_Start(GetModuleHandleW(nullptr),
                                    native_handle(window.sdl_window()),
                                    arguments.c_str(),
                                    ioj_to_unreal.view(),
                                    incoming)};
    ioj_to_unreal.clear();
    if (status != 0) {
        return std::unexpected{std::format("Engine initialization failed ({})", status)};
    }
    return {};
}

auto tick_engine(host::IojToUnrealMessages& ioj_to_unreal,
                 ImDrawData* menu,
                 host::UnrealToIojMessagesView& incoming) -> PlatformResult {
    auto const status{IojGame_Tick(ioj_to_unreal.view(menu), incoming)};
    ioj_to_unreal.clear();
    if (status != 0) {
        return std::unexpected{std::format("Engine tick failed ({})", status)};
    }
    return {};
}

auto shutdown_engine(host::IojToUnrealMessages& ioj_to_unreal,
                     host::UnrealToIojMessagesView& incoming) -> PlatformResult {
    auto const status{IojGame_Shutdown(ioj_to_unreal.view(), incoming)};
    ioj_to_unreal.clear();
    if (status != 0) {
        return std::unexpected{std::format("Game exited with an error ({})", status)};
    }
    return {};
}
}
