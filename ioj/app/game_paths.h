#pragma once

#include "app/application_error.h"
#include <ioj/file_manager.h>

#include <expected>

namespace ioj {
class ApplicationErrors;
struct CliArgs;
class Strings;

struct GamePaths {
    [[nodiscard]] static auto create(Strings const& strings,
                                     FileManager& files,
                                     ApplicationErrors& errors,
                                     CliArgs const& args) noexcept
        -> std::expected<GamePaths, ErrorHandle>;

    FileId project_directory;
    FileId user_directory;
    FileId scripts_directory;
    FileId preferences_path;
};
}
