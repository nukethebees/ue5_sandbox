#include "player/windows/window.h"

#include "player/window.h"

#include <commctrl.h>
#include <SDL3/SDL_properties.h>
#include <SDL3/SDL_video.h>

namespace ioj {
namespace {
auto CALLBACK capture_window_activation(
    HWND hwnd, UINT message, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR context) -> LRESULT {
    // SDL owns the window procedure and its input devices. Slate still needs the window
    // activation notifications for viewport focus, capture and popup dismissal.
    if (message == WM_ACTIVATE || message == WM_ACTIVATEAPP) {
        // Win32 passes the subclass's pointer-sized registration cookie back unchanged.
        // NOLINTNEXTLINE(performance-no-int-to-ptr)
        auto& activations{*reinterpret_cast<std::vector<host::WindowActivation>*>(context)};
        activations.push_back({hwnd, message, wp, lp});
    }
    return DefSubclassProc(hwnd, message, wp, lp);
}
}

auto native_handle(SDL_Window* window) -> HWND {
    return static_cast<HWND>(SDL_GetPointerProperty(
        SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
}

auto connect_unreal_window(Window& window) -> ApplicationResult {
    if (!SetWindowSubclass(native_handle(window.sdl_window()),
                           capture_window_activation,
                           1,
                           reinterpret_cast<DWORD_PTR>(&window.activations()))) {
        return std::unexpected{"Could not forward window messages to Unreal"};
    }
    return {};
}

void disconnect_unreal_window(SDL_Window* window) {
    RemoveWindowSubclass(native_handle(window), capture_window_activation, 1);
}
}
