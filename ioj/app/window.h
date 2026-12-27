#pragma once

#include <ioj/settings/screen_resolution.h>

#include <SDL3/SDL_video.h>

#include <memory>

namespace ioj {
inline constexpr ScreenResolution window_size{960, 540};
using Window = std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)>;
}
