#pragma once

#include <ioj/file_manager.h>

#include <gtest/gtest.h>

#include <initializer_list>
#include <string_view>

namespace ioj::testing {
struct FileContents {
    std::string_view path;
    std::string_view contents;
};

[[nodiscard]] inline auto write_files(std::initializer_list<FileContents> files)
    -> ::testing::AssertionResult {
    FileManager manager;
    for (auto const& file : files) {
        if (auto result{manager.write(manager.register_path(file.path), file.contents)}; !result) {
            return ::testing::AssertionFailure() << file.path << ": " << result.error().operation
                                                 << " failed (" << result.error().code << ")";
        }
    }

    return ::testing::AssertionSuccess();
}
}
