#pragma once

#include "app/application_error.h"
#include <ioj/string_id.h>

#include <optional>
#include <string_view>

namespace ioj {
class ApplicationErrors;
struct CliArgs;
class FileManager;
class Strings;

class GamePaths {
  public:
    GamePaths() noexcept = default;

    auto setup(Strings& strings,
               FileManager& files,
               ApplicationErrors& errors,
               CliArgs const& args,
               std::string_view project_directory) noexcept -> std::optional<ErrorHandle>;

    [[nodiscard]] auto user_directory() const noexcept -> StringId { return user_directory_; }
    [[nodiscard]] auto scripts_directory() const noexcept -> StringId { return scripts_directory_; }
    [[nodiscard]] auto save_directory() const noexcept -> StringId { return save_directory_; }
    [[nodiscard]] auto preferences_path() const noexcept -> StringId { return preferences_path_; }
    [[nodiscard]] auto window_position_path() const noexcept -> StringId {
        return window_position_path_;
    }

  private:
    StringId user_directory_{};
    StringId scripts_directory_{};
    StringId save_directory_{};

    StringId preferences_path_{};
    StringId window_position_path_{};
};
}
