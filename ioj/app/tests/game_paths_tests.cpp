#include "app/application_errors.h"
#include "app/cli_args.h"
#include "app/game_paths.h"
#include <ioj/file_manager.h>
#include <ioj/files.h>
#include <ioj/frame_array.h>
#include <ioj/paths.h>
#include <ioj/strings.h>

#include <gtest/gtest.h>

namespace ioj::tests {
TEST(GamePaths, UserOverrideRedirectsPreferencesAndKeepsProjectPaths) {
    Strings strings;
    ApplicationErrors errors{strings};
    FileManager files;
    CliArgs args{};
    auto const defaults{GamePaths::create(strings, files, errors, args)};
    ASSERT_TRUE(defaults);

    FrameArray<char> buffer;
    auto const user{absolute_path("%LOCALAPPDATA%/NukeTheBees/ioj", buffer)};
    ASSERT_TRUE(user);
    EXPECT_EQ(files.path(defaults->user_directory), *user);
    FrameArray<char> joined;
    EXPECT_EQ(files.path(defaults->preferences_path),
              paths::join(*user, "Config/preferences.scm", joined));
    EXPECT_EQ(files.path(defaults->scripts_directory),
              paths::join(files.path(defaults->project_directory), "LevelScripts", joined));

    args.user_directory = strings.intern("user");
    auto const custom{GamePaths::create(strings, files, errors, args)};
    ASSERT_TRUE(custom);
    auto const directory{absolute_path("user", buffer)};
    ASSERT_TRUE(directory);
    EXPECT_EQ(files.path(custom->user_directory), *directory);
    EXPECT_EQ(files.path(custom->preferences_path),
              paths::join(*directory, "Config/preferences.scm", joined));
    EXPECT_EQ(custom->project_directory, defaults->project_directory);
    EXPECT_EQ(custom->scripts_directory, defaults->scripts_directory);
}
}
