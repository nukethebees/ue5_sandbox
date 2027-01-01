#pragma once

#include <ioj/require.h>

#include <SDL3/SDL_error.h>

#include <source_location>

namespace ioj {
inline void require_sdl(bool success,
                        std::source_location location = std::source_location::current()) noexcept {
    if (!success) {
        require(false, SDL_GetError(), location);
    }
}
}
