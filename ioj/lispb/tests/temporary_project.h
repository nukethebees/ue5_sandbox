#pragma once

#include <ioj/file_manager.h>
#include <ioj/files.h>
#include <ioj/frame_array.h>
#include <ioj/paths.h>

#include <format>
#include <string>
#include <string_view>

namespace lispb::test_support {

class TemporaryProject {
  public:
    TemporaryProject(std::string_view const suite, std::string_view const name) {
        ioj::FrameArray<char> temporary;
        ioj::FrameArray<char> directory;
        auto const base{ioj::temporary_directory(temporary).value()};
        root_ = files_.register_path(
            ioj::paths::join(base, std::format("sandbox-{}-codegen-{}", suite, name), directory));
        files_.remove_tree(root_).value();
        files_.create_directories(root_).value();
        write(".clang-format", "BasedOnStyle: LLVM\nLineEnding: LF\n");
    }

    ~TemporaryProject() { static_cast<void>(files_.remove_tree(root_)); }

    auto root() const noexcept -> std::string_view { return files_.path(root_); }

    void write(std::string_view relative, std::string_view content) {
        ioj::FrameArray<char> buffer;
        auto const path{ioj::paths::join(root(), relative, buffer)};
        files_.create_directories(files_.register_path(ioj::paths::parent(path))).value();
        files_.write(files_.register_path(path), content).value();
    }

    auto read(std::string_view relative) -> std::string {
        ioj::FrameArray<char> buffer;
        ioj::FrameArray<char> bytes;
        auto const id{files_.register_path(ioj::paths::join(root(), relative, buffer))};
        return std::string{files_.read(id, bytes).value()};
    }

    auto missing(std::string_view relative) noexcept -> bool {
        ioj::FrameArray<char> buffer;
        auto const id{files_.register_path(ioj::paths::join(root(), relative, buffer))};
        auto const attributes{files_.attributes(id)};
        return !attributes && ioj::is_missing(attributes.error());
    }

  private:
    ioj::FileManager files_;
    ioj::FileId root_;
};

}
