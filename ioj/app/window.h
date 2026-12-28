#pragma once

#include <SDL3/SDL_video.h>

#include <memory>

namespace ioj {
struct WindowSize {
    int width;
    int height;
};
inline constexpr WindowSize window_size{960, 540};
using Window = std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)>;
}
