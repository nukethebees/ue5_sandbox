#include "player/windows/window.h"

#include "player/window.h"

#include <wtypes.h>

// The SDK property-key declarations require PROPERTYKEY from wtypes.h.
#include <commctrl.h>
#include <propkey.h>
#include <propsys.h>
#include <propvarutil.h>
#include <SDL3/SDL_properties.h>
#include <SDL3/SDL_video.h>
#include <shellapi.h>

#include <format>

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

auto set_diagnostics_taskbar_entry(SDL_Window* window, bool const enabled) -> PlatformResult {
    auto const hwnd{native_handle(window)};
    if (enabled) {
        // A non-activating window needs WS_EX_APPWINDOW to appear on the taskbar at first show.
        auto const style{GetWindowLongPtrW(hwnd, GWL_EXSTYLE)};
        SetLastError(ERROR_SUCCESS);
        if (!SetWindowLongPtrW(hwnd, GWL_EXSTYLE, style | WS_EX_APPWINDOW) && GetLastError()) {
            return std::unexpected{
                std::format("Setting diagnostics taskbar style: {}", GetLastError())};
        }
    }

    IPropertyStore* properties{};
    auto result{SHGetPropertyStoreForWindow(hwnd, IID_PPV_ARGS(&properties))};
    if (SUCCEEDED(result)) {
        PROPVARIANT identity{};
        if (enabled) {
            result = InitPropVariantFromString(L"NukeTheBees.IsleOfJebbers.Diagnostics", &identity);
        }
        if (SUCCEEDED(result)) {
            // An empty value releases the window property before SDL destroys its HWND.
            result = properties->SetValue(PKEY_AppUserModel_ID, identity);
        }
        PropVariantClear(&identity);
        properties->Release();
    }
    if (FAILED(result)) {
        return std::unexpected{std::format("Setting diagnostics taskbar identity: {:#x}",
                                           static_cast<unsigned long>(result))};
    }
    return {};
}

auto connect_unreal_window(Window& window) -> PlatformResult {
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
