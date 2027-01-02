#include "app/game_paths.h"

#include "app/application_errors.h"
#include "app/cli_args.h"
#include <ioj/files.h>
#include <ioj/frame_array.h>
#include <ioj/paths.h>
#include <ioj/strings.h>

#include <string_view>

namespace ioj {
auto GamePaths::create(Strings const& strings,
                       FileManager& files,
                       ApplicationErrors& errors,
                       CliArgs const& args) noexcept -> std::optional<ErrorHandle> {
    auto const override_dir{strings.view(args.level_scripts_dir)};
    auto const scripts_input{override_dir.empty() ? std::string_view{"LevelScripts"}
                                                  : override_dir.as_view()};

    FrameArray<char> scripts_buffer;
    auto const scripts{absolute_path(scripts_input, scripts_buffer)};
    if (!scripts) {
        return errors.add_file_error(scripts_input, scripts.error());
    }

    auto const directory{strings.view(args.user_dir)};
    auto const input{directory.empty() ? std::string_view{R"(%LOCALAPPDATA%/NukeTheBees/ioj)"}
                                       : directory.as_view()};
    FrameArray<char> user_buffer;
    auto const user{absolute_path(input, user_buffer)};
    if (!user) {
        return errors.add_file_error(input, user.error());
    }

    FrameArray<char> joined;
    user_dir = files.register_path(*user);
    preferences_path = files.register_path(paths::join(*user, "Config/preferences.scm", joined));
    scripts_directory = files.register_path(*scripts);

    return {};
}
}
