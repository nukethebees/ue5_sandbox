#pragma once

#include "player/application_errors.h"

#include <expected>
#include <filesystem>

namespace ioj {
struct CliArgs;
class StartupTimings;

auto player_project_directory(ApplicationErrors& errors)
    -> std::expected<std::filesystem::path, ErrorHandle>;
auto run_player(CliArgs args,
                std::filesystem::path const& project_directory,
                ApplicationErrors& errors,
                StartupTimings& timings) -> ApplicationResult;
}
