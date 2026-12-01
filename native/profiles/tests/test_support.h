#pragma once

#include <ioj/profiles/profile_id.h>

#include <filesystem>

namespace ioj::profiles {
struct ProfileDirectory {
    ProfileDirectory()
        : path{std::filesystem::temp_directory_path() / ("native-profiles-" + make_profile_id())} {
        std::filesystem::create_directories(path);
    }
    ~ProfileDirectory() {
        std::error_code ignored;
        std::filesystem::remove_all(path, ignored);
    }
    std::filesystem::path path;
    std::filesystem::path root{path / "profiles"};
};
}
