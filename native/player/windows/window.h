#pragma once

#include "player/engine.h"
#include "player/windows/system.h"

struct SDL_Window;

namespace ioj {
auto native_handle(SDL_Window* window) -> HWND;
auto set_diagnostics_taskbar_entry(SDL_Window* window, bool enabled, wchar_t const* app_id)
    -> PlatformResult;
auto connect_unreal_window(Window& window) -> PlatformResult;
void disconnect_unreal_window(SDL_Window* window);
}
