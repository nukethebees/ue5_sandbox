#pragma once

#include "app/application_error.h"
#include <ioj/file_manager.h>

#include <optional>

namespace ioj {
class ApplicationErrors;
struct CliArgs;
class Strings;

class GamePaths {
  public:
    [[nodiscard]] auto create(Strings const& strings,
                              FileManager& files,
                              ApplicationErrors& errors,
                              CliArgs const& args) noexcept -> std::optional<ErrorHandle>;

    FileId project_directory;
    FileId user_directory;
    FileId scripts_directory;
    FileId preferences_path;
};
}
