#include "ioj_main.h"

#include "app/application.h"
#include "app/cli.h"

#include <SDL3/SDL_init.h>
#include <SDL3/SDL_main.h>

namespace ioj {
auto main(int argc, char** argv) -> int {
    SDL_SetMainReady();
    attach_parent_console();

    auto const game_err_code{Application{}.run(argc, argv)};

    SDL_Quit();

    return game_err_code;
}
}
