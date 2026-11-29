#pragma once

#include <ioj/profiles/profile_id.h>
#include <ioj/profiles/timestamp.h>

#include <chrono>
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

inline auto test_date(int year, unsigned month, unsigned day, int hour = 0, int minute = 0)
    -> Timestamp {
    using namespace std::chrono;
    return duration_cast<seconds>(
               sys_days{std::chrono::year{year} / month / day}.time_since_epoch() + hours{hour} +
               minutes{minute})
        .count();
}
}
