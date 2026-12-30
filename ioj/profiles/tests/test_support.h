#pragma once

#include <ioj/file_manager.h>
#include <ioj/files.h>
#include <ioj/frame_array.h>
#include <ioj/paths.h>
#include <ioj/require.h>

#include <chrono>
#include <format>
#include <string_view>

namespace ioj {
class ProfileDirectory {
  public:
    ProfileDirectory() {
        FrameArray<char> temporary;
        auto const base{temporary_directory(temporary)};
        require(base.has_value(), "Cannot resolve temporary directory");

        FrameArray<char> buffer;
        auto const stamp{std::chrono::steady_clock::now().time_since_epoch().count()};
        auto const path{paths::join(*base, std::format("ioj-profiles-{}", stamp), buffer)};
        directory_ = files_.register_path(path);
        require(files_.create_directory(directory_).has_value(),
                "Cannot create temporary profile directory");
        saves_ = files_.register_path(paths::join(files_.path(directory_), "profiles", buffer));
    }
    ~ProfileDirectory() { (void)files_.remove_tree(directory_); }

    auto root() const noexcept -> std::string_view { return files_.path(saves_); }
    auto files() noexcept -> FileManager& { return files_; }
    auto file(std::string_view name) noexcept -> FileId {
        FrameArray<char> buffer;
        return files_.register_path(paths::join(root(), name, buffer));
    }
  private:
    FileManager files_;
    FileId directory_;
    FileId saves_;
};
}
