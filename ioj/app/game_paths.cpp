#include "app/game_paths.h"

#include "app/application_errors.h"
#include "app/cli_args.h"
#include <ioj/file_manager.h>
#include <ioj/files.h>
#include <ioj/frame_array.h>
#include <ioj/strings.h>

#include <format>
#include <string_view>

namespace ioj {
inline constexpr std::string_view game_dir{R"(%LOCALAPPDATA%/NukeTheBees/ioj)"};

auto GamePaths::setup(Strings& strings,
                      FileManager&,
                      ApplicationErrors& errors,
                      CliArgs const& args,
                      std::string_view project_directory) noexcept -> std::optional<ErrorHandle> {
    auto const input{args.user_directory == FileId{} ? game_dir
                                                     : args.files.path(args.user_directory)};
    FrameArray<char> user_buffer;
    auto const user{absolute_path(input, user_buffer)};
    if (!user) {
        return errors.fatal(ApplicationErrorKind::LocateFiles,
                            std::format("{}: {} failed (Windows error {})",
                                        input,
                                        user.error().operation,
                                        user.error().code));
    }

    user_directory_ = strings.intern(*user);
    scripts_directory_ = strings.intern_joined({project_directory, "/LevelScripts"});
    save_directory_ = strings.intern_joined({*user, "/Saved/SaveGames"});
    preferences_path_ = strings.intern_joined({*user, "/Config/preferences.scm"});
    window_position_path_ = strings.intern_joined({*user, "/Config/window-position.txt"});

    return std::nullopt;
}
}
