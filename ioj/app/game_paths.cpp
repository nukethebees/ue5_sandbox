#include "app/game_paths.h"

#include "app/application_errors.h"
#include "app/cli_args.h"
#include <ioj/files.h>
#include <ioj/frame_array.h>
#include <ioj/paths.h>
#include <ioj/strings.h>

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_filesystem.h>

#include <string_view>

namespace ioj {
auto GamePaths::create(Strings const& strings,
                       FileManager& files,
                       ApplicationErrors& errors,
                       CliArgs const& args) noexcept -> std::expected<GamePaths, ErrorHandle> {
    auto const base{SDL_GetBasePath()};
    if (!base) {
        return std::unexpected{errors.fatal(ApplicationErrorKind::SdlError, SDL_GetError())};
    }

    // SDL includes the trailing separator in its UTF-8 executable directory.
    auto const binary_directory{paths::parent(base)};
    auto const project{paths::parent(paths::parent(binary_directory))};

    auto const directory{strings.view(args.user_directory)};
    auto const input{directory.empty() ? std::string_view{R"(%LOCALAPPDATA%/NukeTheBees/ioj)"}
                                       : directory.as_view()};
    FrameArray<char> user_buffer;
    auto const user{absolute_path(input, user_buffer)};
    if (!user) {
        return std::unexpected{errors.add_file_error(input, user.error())};
    }

    FrameArray<char> joined;
    return GamePaths{
        .project_directory = files.register_path(project),
        .user_directory = files.register_path(*user),
        .scripts_directory = files.register_path(paths::join(project, "LevelScripts", joined)),
        .preferences_path =
            files.register_path(paths::join(*user, "Config/preferences.scm", joined)),
    };
}
}
